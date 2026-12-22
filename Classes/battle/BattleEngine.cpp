#include "BattleEngine.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <limits>
#include <new>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace battle {
namespace {

ValidationResult validateConfig(const BattleConfig &config,
                                const ContentRegistry &content) {
  if (config.players.empty() || config.players.size() > 2 ||
      config.enemies.empty() ||
      config.enemies.size() >
          std::numeric_limits<EntityId>::max() - config.players.size()) {
    return {BattleError::InvalidConfig,
            "战斗需要一至两名玩家及至少一名敌人，且单位 ID 不得溢出。"};
  }
  const auto &rules = config.rules;
  if (rules.energyPerTurn < 0 || rules.cardsPerTurn < 0 ||
      rules.maxHandSize <= 0) {
    return {BattleError::InvalidConfig,
            "基础能量和抽牌量须非负，手牌上限须为正。"};
  }

  CardInstanceId cardCount = 0;
  for (const auto &setup : config.players) {
    const int hp = setup.initialHp.value_or(setup.maxHp);
    const int retain = setup.blockRetainPercent.value_or(0);
    if (setup.maxHp <= 0 || hp <= 0 || hp > setup.maxHp || retain < 0 ||
        retain > 100) {
      return {BattleError::InvalidConfig, "玩家生命值或格挡保留比例超出范围。"};
    }
    if (setup.deck.size() >
        std::numeric_limits<CardInstanceId>::max() - cardCount) {
      return {BattleError::InvalidConfig, "卡牌实例 ID 超出范围。"};
    }
    cardCount += setup.deck.size();
    const auto character = content.findCharacter(setup.characterId);
    if (!character) {
      return {BattleError::InvalidContent, "未注册角色：" + setup.characterId};
    }
    const auto &hero = character->get();
    for (const auto *deck : {&hero.startingDeck, &setup.deck}) {
      for (const auto &id : *deck) {
        if (!content.findCard(id)) {
          return {BattleError::InvalidContent, "未注册卡牌：" + id};
        }
      }
    }
    for (const auto &id : hero.startingRelics) {
      if (!content.findRelic(id)) {
        return {BattleError::InvalidContent, "未注册初始遗物：" + id};
      }
    }
    std::unordered_set<RelicId> seen;
    for (const auto &id : setup.relics) {
      if (!seen.insert(id).second) {
        return {BattleError::InvalidConfig, "玩家持有重复遗物：" + id};
      }
      if (!content.findRelic(id)) {
        return {BattleError::InvalidContent, "未注册遗物：" + id};
      }
    }
  }
  for (const auto &setup : config.enemies) {
    const auto enemy = content.findEnemy(setup.enemyId);
    if (!enemy) {
      return {BattleError::InvalidContent, "未注册敌人：" + setup.enemyId};
    }
    const int maxHp = enemy->get().maxHp;
    const int hp = setup.initialHp.value_or(maxHp);
    if (hp <= 0 || hp > maxHp) {
      return {BattleError::InvalidConfig, "敌人生命值超出范围。"};
    }
  }
  return {};
}

// 单位按 ID 顺序存放，死亡后也不移除。查询时保留传入状态的 const 属性。
bool isPlayer(const BattleState &state, EntityId id) {
  return id != 0 && id <= state.players.size();
}

template <typename State>
auto findUnit(State &state, EntityId id)
    -> decltype(&state.players.front().unit) {
  if (isPlayer(state, id)) {
    return &state.players[id - 1].unit;
  }
  if (id == 0 || id > state.players.size() + state.enemies.size()) {
    return nullptr;
  }
  return &state.enemies[id - state.players.size() - 1].unit;
}

template <typename Hand> auto findCardInHand(Hand &hand, CardInstanceId id) {
  return std::find_if(hand.begin(), hand.end(),
                      [id](const CardInstance &card) { return card.id == id; });
}

// 开战时已校验所有引用，定义的生命周期由固定的注册表保证。
template <typename Definition>
const Definition &requireDefinition(
    std::optional<std::reference_wrapper<const Definition>> entry) {
  return entry.value().get();
}

bool validTarget(const BattleState &state, EntityId playerId, TargetType type,
                 std::optional<EntityId> targetId) {
  if (type == TargetType::None || type == TargetType::Self) {
    return !targetId;
  }
  const auto *target = findUnit(state, targetId.value_or(0));
  if (!target || target->hp == 0) {
    return false;
  }
  switch (type) {
  case TargetType::SingleEnemy:
    return !isPlayer(state, target->id);
  case TargetType::SingleAlly:
    return isPlayer(state, target->id) && target->id != playerId;
  case TargetType::SingleUnit:
    return true;
  default:
    return false;
  }
}

int checkedAdd(int current, int amount) {
  if (amount > std::numeric_limits<int>::max() - current) {
    throw std::overflow_error("战斗数值溢出。");
  }
  return current + amount;
}

// 预告与实际攻击共用此公式。只对正值基础伤害应用修正，最终结果向下取整。
int attackDamage(int amount, const UnitState &source, const UnitState &target) {
  if (amount == 0) {
    return 0;
  }
  const int percent =
      100 - (source.weak > 0 ? 25 : 0) + (target.vulnerable > 0 ? 25 : 0);
  const auto adjusted =
      (static_cast<std::int64_t>(amount) + source.strength) * percent / 100;
  if (adjusted > std::numeric_limits<int>::max()) {
    throw std::overflow_error("攻击伤害超出范围。");
  }
  return static_cast<int>(adjusted);
}

template <typename Effect> int effectAmount(const Effect &effect) {
  if constexpr (std::is_same_v<Effect, DrawCards>) {
    return effect.count;
  } else if constexpr (std::is_same_v<Effect, ApplyPoison> ||
                       std::is_same_v<Effect, RemovePoison>) {
    return effect.stacks;
  } else {
    return effect.amount;
  }
}

struct Source {
  std::optional<EntityId> unit = std::nullopt;
  std::optional<CardInstanceId> card = std::nullopt;
  std::optional<RelicId> relic = std::nullopt;
  bool modifyDamage = false; // 攻击牌或敌人行动的直接效果。
};

// 一次开战或玩家操作的临时副本。只保留本批事件，序号从已提交的日志长度续接。
struct Resolution {
  const ContentRegistry &content;
  BattleState state;
  std::mt19937 rng;
  std::uint64_t lastSequence;
  std::vector<BattleEvent> events;

  const BattleEvent &record(BattleEventData data, const Source &source = {}) {
    if (lastSequence == std::numeric_limits<std::uint64_t>::max()) {
      throw std::overflow_error("事件序号超出范围。");
    }
    events.push_back({++lastSequence, state.revision, state.round, source.unit,
                      source.card, source.relic, std::move(data)});
    return events.back();
  }

  // 洗牌与随机弃牌共用 V1 的整数取样方式，保持固定种子的跨标准库可复现性。
  std::size_t sampleIndex(std::size_t n) {
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    const auto limit = max - max % n;
    std::uint64_t sample;
    do {
      sample = static_cast<std::uint64_t>(rng()) << 32;
      sample |= rng();
    } while (sample >= limit);
    return static_cast<std::size_t>(sample % n);
  }

  void shuffle(PlayerState &player) {
    auto &pile = player.drawPile;
    // 固定 Fisher-Yates 洗牌，避免不同标准库的 std::shuffle 改变牌序。
    for (auto n = pile.size(); n > 1; --n) {
      std::swap(pile[n - 1], pile[sampleIndex(n)]);
    }
    record(DeckShuffled{player.unit.id, pile.size()});
  }

  void draw(PlayerState &player, int count, const Source &source = {}) {
    while (count > 0 && player.hand.size() <
                            static_cast<std::size_t>(state.rules.maxHandSize)) {
      if (player.drawPile.empty()) {
        if (player.discardPile.empty()) {
          break;
        }
        player.drawPile.swap(player.discardPile);
        shuffle(player);
      }
      player.hand.push_back(std::move(player.drawPile.back()));
      player.drawPile.pop_back();
      record(CardDrawn{player.unit.id, player.hand.back()}, source);
      --count;
    }
  }

  void discardRandom(PlayerState &player, int count, const Source &source) {
    auto &hand = player.hand;
    if (static_cast<std::size_t>(count) >= hand.size()) {
      // 全弃时使用原手牌顺序，不消耗随机数。
      for (auto &card : hand) {
        player.discardPile.push_back(std::move(card));
        record(CardDiscarded{player.unit.id, player.discardPile.back()},
               source);
      }
      hand.clear();
      return;
    }
    for (int i = 0; i < count; ++i) {
      const auto it = hand.begin() + sampleIndex(hand.size());
      player.discardPile.push_back(std::move(*it));
      hand.erase(it);
      record(CardDiscarded{player.unit.id, player.discardPile.back()}, source);
    }
  }

  void setEnergy(PlayerState &player, int energy, const Source &source) {
    if (player.energy != energy) {
      const int previous = std::exchange(player.energy, energy);
      record(EnergyChanged{player.unit.id, previous, energy}, source);
    }
  }

  void setPoison(UnitState &target, int stacks, const Source &source) {
    if (target.poison != stacks) {
      const int previous = std::exchange(target.poison, stacks);
      record(PoisonChanged{target.id, previous, stacks}, source);
    }
  }

  void setStatus(UnitState &target, StatusType type, int &current, int next,
                 const Source &source) {
    if (current != next) {
      const int previous = std::exchange(current, next);
      record(StatusChanged{target.id, type, previous, next}, source);
    }
  }

  void applyStatus(UnitState &target, const ApplyStatus &effect,
                   const Source &source) {
    int *current = nullptr;
    switch (effect.type) {
    case StatusType::Strength:
      current = &target.strength;
      break;
    case StatusType::Dexterity:
      current = &target.dexterity;
      break;
    case StatusType::Vulnerable:
      current = &target.vulnerable;
      break;
    case StatusType::Weak:
      current = &target.weak;
      break;
    case StatusType::Metallicize:
      current = &target.metallicize;
      break;
    case StatusType::Barricade:
      if (target.hp > 0 && effect.amount > 0 && !target.barricade) {
        target.barricade = true;
        record(StatusChanged{target.id, effect.type, 0, 1}, source);
      }
      return;
    case StatusType::NoxiousFumes:
      if (!isPlayer(state, target.id)) {
        throw std::invalid_argument("毒雾目标须为玩家。");
      }
      current = &target.noxiousFumes;
      break;
    default:
      throw std::invalid_argument("未知的状态类型。");
    }
    if (target.hp > 0 && effect.amount > 0) {
      setStatus(target, effect.type, *current,
                checkedAdd(*current, effect.amount), source);
    }
  }

  void setAttackCount(PlayerState &player, int count, const Source &source) {
    if (player.attacksPlayedThisTurn != count) {
      const int previous = std::exchange(player.attacksPlayedThisTurn, count);
      record(AttackCountChanged{player.unit.id, previous, count}, source);
    }
  }

  void setIntent(EnemyState &enemy, std::optional<EnemyIntent> next) {
    const auto &old = enemy.intent;
    if ((!old && !next) ||
        (old && next && old->actionId == next->actionId &&
         old->type == next->type && old->targetIds == next->targetIds &&
         old->amount == next->amount &&
         old->estimatedDamageByTarget == next->estimatedDamageByTarget)) {
      return;
    }
    enemy.intent = std::move(next);
    record(EnemyIntentChanged{enemy.unit.id, enemy.intent}, {enemy.unit.id});
  }

  void recordDeath(const UnitState &unit, const Source &source) {
    if (unit.hp == 0) {
      record(UnitDied{unit.id}, source);
      if (!isPlayer(state, unit.id)) {
        setIntent(state.enemies[unit.id - state.players.size() - 1],
                  std::nullopt);
      }
    }
  }

  bool checkEnd() {
    const auto alive = [](const auto &participant) {
      return participant.unit.hp > 0;
    };
    if (std::none_of(state.players.begin(), state.players.end(), alive)) {
      state.outcome = BattleOutcome::Defeat;
    } else if (std::none_of(state.enemies.begin(), state.enemies.end(),
                            alive)) {
      state.outcome = BattleOutcome::Victory;
    } else {
      return false;
    }
    for (auto &enemy : state.enemies) {
      setIntent(enemy, std::nullopt);
    }
    if (state.outcome == BattleOutcome::Victory) {
      const BattleEvent victory = record(VictoryDecided{});
      for (const auto &player : state.players) {
        triggerRelics(player, RelicTrigger::Victory, victory);
      }
    }
    state.phase = BattlePhase::Finished;
    record(BattleEnded{state.outcome});
    return true;
  }

  void loseHp(UnitState &unit, int amount, HpLossCause cause,
              const Source &source) {
    const int lost = std::min(unit.hp, amount);
    unit.hp -= lost;
    record(HpLost{unit.id, lost, cause}, source);
  }

  void checkPhaseTransition(UnitState &unit, int previousHp) {
    if (unit.hp == 0 || unit.hp >= previousHp || isPlayer(state, unit.id)) {
      return;
    }
    auto &enemy = state.enemies[unit.id - state.players.size() - 1];
    const auto &definition =
        requireDefinition(content.findEnemy(enemy.definitionId));
    if (!definition.checkPhaseTransition) {
      return;
    }
    const auto transition =
        definition.checkPhaseTransition(state, enemy, previousHp);
    if (!transition) {
      return;
    }
    if (transition->nextPhase <= enemy.phaseIndex) {
      throw std::invalid_argument("敌人阶段须递增。");
    }
    const int previous = std::exchange(enemy.phaseIndex, transition->nextPhase);
    record(EnemyPhaseChanged{unit.id, previous, enemy.phaseIndex}, {unit.id});
    // 转阶段的追加效果由该敌人发起，且不会递归触发其他转阶段回调。
    applyEffects(transition->effects, {unit.id}, false);
  }

  template <typename Effect>
  void apply(const Effect &effect, const Source &source, bool allowTransition,
             [[maybe_unused]] std::optional<EntityId> playingPlayer) {
    auto *target = findUnit(state, effect.targetId);
    const int amount = effectAmount(effect);
    if (!target || amount < 0) {
      throw std::invalid_argument("效果目标不存在或数值为负。");
    }
    if constexpr (std::is_same_v<Effect, DrawCards> ||
                  std::is_same_v<Effect, GainEnergy> ||
                  std::is_same_v<Effect, DiscardRandomCards>) {
      if (!isPlayer(state, target->id)) {
        throw std::invalid_argument("抽牌、弃牌及获得能量的目标须为玩家。");
      }
    }
    if constexpr (std::is_same_v<Effect, ApplyStatus>) {
      applyStatus(*target, effect, source);
      return;
    }
    if (amount == 0 || target->hp == 0) {
      return;
    }

    if constexpr (std::is_same_v<Effect, Damage>) {
      const int incoming =
          source.modifyDamage
              ? attackDamage(amount, *findUnit(state, *source.unit), *target)
              : amount;
      const int previousHp = target->hp;
      const int absorbed = std::min(target->block, incoming);
      const int lost = std::min(target->hp, incoming - absorbed);
      target->block -= absorbed;
      target->hp -= lost;
      record(DamageDealt{target->id, incoming, absorbed, lost}, source);
      recordDeath(*target, source);
      if (allowTransition) {
        checkPhaseTransition(*target, previousHp);
      }
    } else if constexpr (std::is_same_v<Effect, GainBlock>) {
      const int gained = effect.applyDexterity && playingPlayer == target->id &&
                                 source.unit == target->id
                             ? checkedAdd(amount, target->dexterity)
                             : amount;
      target->block = checkedAdd(target->block, gained);
      record(BlockGained{target->id, gained}, source);
    } else if constexpr (std::is_same_v<Effect, LoseHp>) {
      const int previousHp = target->hp;
      loseHp(*target, amount, HpLossCause::Direct, source);
      recordDeath(*target, source);
      if (allowTransition) {
        checkPhaseTransition(*target, previousHp);
      }
    } else if constexpr (std::is_same_v<Effect, Heal>) {
      const int healed = std::min(amount, target->maxHp - target->hp);
      if (healed > 0) {
        target->hp += healed;
        record(HpHealed{target->id, healed}, source);
      }
    } else if constexpr (std::is_same_v<Effect, ApplyPoison>) {
      setPoison(*target, checkedAdd(target->poison, amount), source);
    } else if constexpr (std::is_same_v<Effect, RemovePoison>) {
      setPoison(*target, std::max(0, target->poison - amount), source);
    } else if constexpr (std::is_same_v<Effect, DrawCards>) {
      draw(state.players[target->id - 1], amount, source);
    } else if constexpr (std::is_same_v<Effect, GainEnergy>) {
      auto &player = state.players[target->id - 1];
      setEnergy(player, checkedAdd(player.energy, amount), source);
    } else if constexpr (std::is_same_v<Effect, DiscardRandomCards>) {
      discardRandom(state.players[target->id - 1], amount, source);
    }
  }

  // 整批结算后由调用方完成出牌或敌人行动的收尾，再判定胜负。
  void applyEffects(const std::vector<BattleEffect> &effects,
                    const Source &origin, bool allowTransition = true) {
    const auto playingPlayer = origin.card ? origin.unit : std::nullopt;
    for (const auto &effect : effects) {
      Source source = origin;
      if (effect.sourceId) {
        if (!findUnit(state, *effect.sourceId)) {
          throw std::invalid_argument("效果来源单位不存在。");
        }
        source.unit = effect.sourceId;
      }
      std::visit(
          [&](const auto &data) {
            apply(data, source, allowTransition, playingPlayer);
          },
          effect.data);
    }
  }

  void triggerRelics(const PlayerState &owner, RelicTrigger trigger,
                     const BattleEvent &event) {
    for (const auto &id : owner.relics) {
      if (owner.unit.hp == 0 || (trigger != RelicTrigger::Victory &&
                                 state.outcome != BattleOutcome::Undecided)) {
        break;
      }
      const auto &relic = requireDefinition(content.findRelic(id));
      if (std::find(relic.triggers.begin(), relic.triggers.end(), trigger) ==
          relic.triggers.end()) {
        continue;
      }
      const auto effects = relic.generateEffects(state, owner.unit.id, event);
      if (effects.empty()) {
        continue;
      }
      if (trigger == RelicTrigger::Victory) {
        for (const auto &effect : effects) {
          const auto *heal = std::get_if<Heal>(&effect.data);
          if (!heal || !isPlayer(state, heal->targetId) ||
              state.players[heal->targetId - 1].unit.hp == 0) {
            throw std::invalid_argument("胜利遗物只能治疗存活玩家。");
          }
        }
      }
      const Source source{owner.unit.id, std::nullopt, id};
      record(RelicTriggered{owner.unit.id, id, event.sequence}, source);
      applyEffects(effects, source);
      if (trigger != RelicTrigger::Victory && checkEnd()) {
        return;
      }
    }
  }

  void refreshIntent(EnemyState &enemy, const EnemyDefinition &definition) {
    auto intent = definition.generateIntent(state, enemy);
    if (intent.actionId.empty() || intent.amount.value_or(0) < 0) {
      throw std::invalid_argument("敌人行动 ID 为空或意图数值为负。");
    }
    switch (intent.type) {
    case EnemyIntentType::Attack:
      if (intent.targetIds.empty()) {
        throw std::invalid_argument("攻击意图缺少目标。");
      }
      break;
    case EnemyIntentType::Defend:
    case EnemyIntentType::ApplyPoison:
    case EnemyIntentType::Other:
      break;
    default:
      throw std::invalid_argument("未知的敌人意图类型。");
    }
    intent.estimatedDamageByTarget.clear();
    for (const auto id : intent.targetIds) {
      const auto *unit = findUnit(state, id);
      if (!unit || unit->hp == 0) {
        throw std::invalid_argument("敌人意图指向不存在或已死亡的单位。");
      }
      if (intent.type == EnemyIntentType::Attack && intent.amount) {
        intent.estimatedDamageByTarget.push_back(
            attackDamage(*intent.amount, enemy.unit, *unit));
      }
    }
    setIntent(enemy, std::move(intent));
  }

  void refreshIntents() {
    for (auto &enemy : state.enemies) {
      if (enemy.unit.hp > 0) {
        refreshIntent(enemy,
                      requireDefinition(content.findEnemy(enemy.definitionId)));
      }
    }
  }

  // 多段攻击可重复命中已预告的目标，逐次核对基础数值。
  template <typename Effect>
  static void checkIntentEffects(const EnemyIntent &intent,
                                 const std::vector<BattleEffect> &effects) {
    const auto &ids = intent.targetIds;
    auto next = ids.begin();
    bool found = false;
    for (const auto &effect : effects) {
      const auto *data = std::get_if<Effect>(&effect.data);
      if (!data) {
        continue;
      }
      found = true;
      if (intent.amount && *intent.amount != effectAmount(*data)) {
        throw std::invalid_argument("敌人效果数值与预告不符。");
      }
      if (ids.empty()) {
        continue;
      }
      if (next != ids.end() && *next == data->targetId) {
        ++next;
      } else if (std::find(ids.begin(), next, data->targetId) == next) {
        throw std::invalid_argument("敌人效果目标与预告不符。");
      }
    }
    if (!found || next != ids.end()) {
      throw std::invalid_argument("敌人行动缺少预告中的效果。");
    }
  }

  void act(EnemyState &enemy) {
    // 前序行动或本次中毒都可能改变目标或招式。行动中敌人自身也可能死亡，故保留意图副本。
    const auto &definition =
        requireDefinition(content.findEnemy(enemy.definitionId));
    refreshIntent(enemy, definition);
    const EnemyIntent intent = *enemy.intent;
    record(EnemyAction{enemy.unit.id, intent}, {enemy.unit.id});
    const auto effects = definition.generateEffects(state, enemy, intent);
    // 复合行动中的附带攻击也不能命中预告以外的单位。
    if (intent.type != EnemyIntentType::Attack) {
      const auto &ids = intent.targetIds;
      for (const auto &effect : effects) {
        const auto *hit = std::get_if<Damage>(&effect.data);
        if (hit &&
            std::find(ids.begin(), ids.end(), hit->targetId) == ids.end()) {
          throw std::invalid_argument("敌人攻击了未预告的目标。");
        }
      }
    }
    switch (intent.type) {
    case EnemyIntentType::Attack:
      checkIntentEffects<Damage>(intent, effects);
      break;
    case EnemyIntentType::Defend:
      checkIntentEffects<GainBlock>(intent, effects);
      break;
    case EnemyIntentType::ApplyPoison:
      checkIntentEffects<ApplyPoison>(intent, effects);
      break;
    case EnemyIntentType::Other:
      break;
    }
    applyEffects(effects, {enemy.unit.id, std::nullopt, std::nullopt, true});
    enemy.actionHistory.push_back(intent.actionId);
    setIntent(enemy, std::nullopt);
    record(TurnEnded{enemy.unit.id, state.phase}, {enemy.unit.id});
    endTurnStatus(enemy.unit);
  }

  BattleEvent beginTurn(UnitState &unit) {
    const BattleEvent started =
        record(TurnStarted{unit.id, state.phase}, {unit.id});
    const int retained =
        unit.barricade
            ? unit.block
            : static_cast<int>(static_cast<std::int64_t>(unit.block) *
                               unit.blockRetainPercent / 100);
    if (unit.block > retained) {
      const int lost = unit.block - retained;
      unit.block = retained;
      record(BlockLost{unit.id, lost});
    }
    if (unit.poison > 0) {
      const int previousHp = unit.hp;
      loseHp(unit, unit.poison, HpLossCause::Poison, {});
      setPoison(unit, unit.poison - 1, {});
      recordDeath(unit, {});
      checkPhaseTransition(unit, previousHp);
      checkEnd();
    }
    return started;
  }

  void endTurnStatus(UnitState &unit) {
    if (unit.hp == 0) {
      return;
    }
    const Source source{unit.id};
    if (unit.metallicize > 0) {
      unit.block = checkedAdd(unit.block, unit.metallicize);
      record(BlockGained{unit.id, unit.metallicize}, source);
    }
    setStatus(unit, StatusType::Weak, unit.weak, std::max(0, unit.weak - 1),
              source);
    setStatus(unit, StatusType::Vulnerable, unit.vulnerable,
              std::max(0, unit.vulnerable - 1), source);
  }

  void beginPlayerPhase() {
    state.phase = BattlePhase::PlayerTurn;
    for (auto &player : state.players) {
      player.turnEnded = false;
      setAttackCount(player, 0, {player.unit.id});
    }
    for (auto &player : state.players) {
      if (player.unit.hp == 0) {
        continue;
      }
      const BattleEvent started = beginTurn(player.unit);
      if (state.phase == BattlePhase::Finished) {
        return;
      }
      if (player.unit.hp == 0) {
        continue;
      }
      setEnergy(player, state.rules.energyPerTurn, {player.unit.id});
      if (player.unit.noxiousFumes > 0) {
        for (auto &enemy : state.enemies) {
          if (enemy.unit.hp > 0) {
            setPoison(enemy.unit,
                      checkedAdd(enemy.unit.poison, player.unit.noxiousFumes),
                      {player.unit.id});
          }
        }
      }
      if (state.round == 1) {
        triggerRelics(player, RelicTrigger::OpeningTurn, started);
        if (state.phase == BattlePhase::Finished) {
          return;
        }
      }
      if (player.unit.hp > 0) {
        draw(player, state.rules.cardsPerTurn);
      }
    }
    refreshIntents();
  }

  void advanceRound() {
    // 所有存活玩家均结束后才统一弃牌，包括结束回合遗物刚抽到的牌。
    for (auto &player : state.players) {
      if (player.unit.hp == 0) {
        continue;
      }
      while (!player.hand.empty()) {
        player.discardPile.push_back(std::move(player.hand.back()));
        player.hand.pop_back();
        record(CardDiscarded{player.unit.id, player.discardPile.back()},
               {player.unit.id});
      }
    }
    state.phase = BattlePhase::EnemyTurn;
    for (auto &enemy : state.enemies) {
      if (enemy.unit.hp == 0) {
        continue;
      }
      beginTurn(enemy.unit);
      if (state.phase == BattlePhase::Finished) {
        return;
      }
      if (enemy.unit.hp > 0) {
        act(enemy);
        if (checkEnd()) {
          return;
        }
      }
    }
    if (state.round == std::numeric_limits<std::uint32_t>::max()) {
      throw std::overflow_error("回合数超出范围。");
    }
    ++state.round;
    beginPlayerPhase();
  }

  void start(const BattleConfig &config) {
    rng.seed(config.randomSeed);
    state.rules = config.rules;
    state.round = 1;
    state.phase = BattlePhase::PlayerTurn;
    EntityId unitId = 0;
    CardInstanceId cardId = 0;
    for (const auto &setup : config.players) {
      auto &player = state.players.emplace_back();
      const auto &hero =
          requireDefinition(content.findCharacter(setup.characterId));
      player.unit.id = ++unitId;
      player.unit.maxHp = setup.maxHp;
      player.unit.hp = setup.initialHp.value_or(setup.maxHp);
      player.unit.blockRetainPercent =
          setup.blockRetainPercent.value_or(hero.blockRetainPercent);
      player.characterId = setup.characterId;
      player.relics = setup.relics;
      for (const auto &id : setup.deck) {
        player.drawPile.push_back({++cardId, id});
      }
    }
    for (const auto &setup : config.enemies) {
      auto &enemy = state.enemies.emplace_back();
      enemy.unit.id = ++unitId;
      enemy.unit.maxHp =
          requireDefinition(content.findEnemy(setup.enemyId)).maxHp;
      enemy.unit.hp = setup.initialHp.value_or(enemy.unit.maxHp);
      enemy.definitionId = setup.enemyId;
    }

    // 每个原始触发事件均按值保存，后续记录事件时 events 可能扩容。
    const BattleEvent started = record(BattleStarted{});
    for (auto &player : state.players) {
      shuffle(player);
    }
    for (const auto &player : state.players) {
      triggerRelics(player, RelicTrigger::BattleStarted, started);
      if (state.phase == BattlePhase::Finished) {
        return;
      }
    }
    beginPlayerPhase();
  }

  void playCard(PlayerState &player, const PlayCard &play) {
    const auto it = findCardInHand(player.hand, play.cardInstanceId);
    const auto &definition =
        requireDefinition(content.findCard(it->definitionId));
    const EntityId id = player.unit.id;
    const Source source{id, it->id, std::nullopt,
                        definition.type == CardType::Attack};
    setEnergy(player, player.energy - definition.cost, source);

    // 卡牌暂时不在任何牌堆中。即使效果触发洗牌，也不能抽回正在结算的牌。
    const CardInstance card = std::move(*it);
    player.hand.erase(it);
    const auto target = definition.targetType == TargetType::Self
                            ? std::optional<EntityId>{id}
                            : play.targetId;
    const BattleEvent played = record(CardPlayed{id, card, target}, source);
    if (definition.type == CardType::Attack) {
      setAttackCount(player, checkedAdd(player.attacksPlayedThisTurn, 1),
                     source);
    }
    applyEffects(definition.generateEffects(state, id, card, target), source);
    if (definition.type == CardType::Power) {
      player.activePowers.push_back(card);
      record(PowerActivated{id, card}, source);
    } else if (definition.exhaust) {
      player.exhaustPile.push_back(card);
      record(CardExhausted{id, card}, source);
    } else {
      player.discardPile.push_back(card);
      record(CardDiscarded{id, card}, source);
    }
    if (!checkEnd()) {
      triggerRelics(player, RelicTrigger::CardPlayed, played);
    }
  }

  void execute(const BattleCommand &command) {
    auto &player = state.players[command.playerId - 1];
    if (const auto *play = std::get_if<PlayCard>(&command.operation)) {
      playCard(player, *play);
    } else {
      player.turnEnded = true;
      const BattleEvent ended =
          record(TurnEnded{command.playerId, state.phase}, {command.playerId});
      triggerRelics(player, RelicTrigger::TurnEnded, ended);
      if (state.phase != BattlePhase::Finished) {
        endTurnStatus(player.unit);
      }
    }
    resumePlayerPhase();
  }

  void resumePlayerPhase() {
    if (state.phase == BattlePhase::Finished) return;
    refreshIntents();
    // 出牌或退场都可能使所有剩余玩家已经结束回合。
    if (std::all_of(state.players.begin(), state.players.end(),
                    [](const PlayerState &p) {
                      return p.unit.hp == 0 || p.turnEnded;
                    })) {
      advanceRound();
    }
  }
};

} // namespace

struct BattleEngine::Impl {
  explicit Impl(ContentRegistry definitions)
      : content(std::move(definitions)) {}

  const ContentRegistry content;
  BattleState state;
  std::mt19937 rng;
  std::vector<BattleEvent> log;
  struct Absence {
    EntityId id;
    int hp;
    std::uint32_t round;
  };
  std::optional<Absence> absent;

  BattleResult failure(ValidationResult status) const {
    return {std::move(status), state, {}};
  }

  template <typename Operation> BattleResult resolve(Operation operation) {
    Resolution pending{content, state, rng, log.size(), {}};
    try {
      if (pending.state.revision == std::numeric_limits<std::uint64_t>::max()) {
        throw std::overflow_error("战斗版本号超出范围。");
      }
      ++pending.state.revision;
      operation(pending);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &error) {
      return failure({BattleError::InvalidContent, error.what()});
    } catch (...) {
      return failure({BattleError::InvalidContent, "内容回调抛出异常。"});
    }

    // 先备妥独立返回值。日志扩容成功后只移动已构造的事件和状态，不再执行内容回调。
    BattleResult result{{}, pending.state, pending.events};
    static_assert(std::is_nothrow_move_constructible_v<BattleEvent>);
    static_assert(std::is_nothrow_move_assignable_v<BattleState>);
    static_assert(std::is_nothrow_move_assignable_v<std::mt19937>);
    log.insert(log.end(), std::make_move_iterator(pending.events.begin()),
               std::make_move_iterator(pending.events.end()));
    state = std::move(pending.state);
    rng = std::move(pending.rng);
    return result;
  }
};

BattleEngine::BattleEngine(ContentRegistry content)
    : impl(std::make_unique<Impl>(std::move(content))) {}

BattleEngine::~BattleEngine() = default;

BattleResult BattleEngine::startBattle(const BattleConfig &config) {
  if (impl->state.phase != BattlePhase::NotStarted) {
    return impl->failure(
        {BattleError::BattleAlreadyStarted, "本引擎已开始战斗。"});
  }
  auto status = validateConfig(config, impl->content);
  if (!status.succeeded()) {
    return impl->failure(std::move(status));
  }
  return impl->resolve(
      [&config](Resolution &pending) { pending.start(config); });
}

ValidationResult BattleEngine::validate(const BattleCommand &command) const {
  const auto &state = impl->state;
  if (state.phase == BattlePhase::NotStarted) {
    return {BattleError::BattleNotStarted, "战斗尚未开始。"};
  }
  if (state.phase == BattlePhase::Finished) {
    return {BattleError::BattleAlreadyFinished, "战斗已结束。"};
  }
  if (state.phase != BattlePhase::PlayerTurn) {
    return {BattleError::WrongPhase, "当前不是玩家阶段。"};
  }
  if (!isPlayer(state, command.playerId)) {
    return {BattleError::InvalidPlayer, "玩家 ID 无效。"};
  }
  const auto &player = state.players[command.playerId - 1];
  if (player.unit.hp == 0) {
    return {BattleError::PlayerDead, "该玩家已阵亡。"};
  }
  if (player.turnEnded) {
    return {BattleError::TurnAlreadyEnded, "该玩家已结束本回合。"};
  }
  if (const auto *play = std::get_if<PlayCard>(&command.operation)) {
    const auto card = findCardInHand(player.hand, play->cardInstanceId);
    if (card == player.hand.end()) {
      return {BattleError::CardNotInHand, "该卡牌实例不在玩家手中。"};
    }
    const auto definition = impl->content.findCard(card->definitionId);
    if (!definition) {
      return {BattleError::InvalidContent, "未注册卡牌：" + card->definitionId};
    }
    if (player.energy < definition->get().cost) {
      return {BattleError::NotEnoughEnergy, "能量不足。"};
    }
    if (!validTarget(state, command.playerId, definition->get().targetType,
                     play->targetId)) {
      return {BattleError::InvalidTarget, "目标不符合卡牌要求或已阵亡。"};
    }
  }
  return {};
}

BattleResult BattleEngine::execute(const BattleCommand &command) {
  auto status = validate(command);
  if (!status.succeeded()) {
    return impl->failure(std::move(status));
  }
  return impl->resolve(
      [&command](Resolution &pending) { pending.execute(command); });
}

BattleResult BattleEngine::withdrawPlayer(EntityId playerId) {
  const auto &state = impl->state;
  if (state.phase != BattlePhase::PlayerTurn || state.players.size() != 2 ||
      !isPlayer(state, playerId) || state.players[0].unit.hp <= 0 ||
      state.players[1].unit.hp <= 0) {
    return impl->failure({BattleError::InvalidPlayer, "无法让该角色退场。"});
  }
  const Impl::Absence saved{playerId, state.players[playerId - 1].unit.hp, state.round};
  auto result = impl->resolve([playerId](Resolution &pending) {
    // Zero HP is the engine's inactive slot. Withdrawal causes no damage or death triggers.
    pending.state.players[playerId - 1].unit.hp = 0;
    pending.resumePlayerPhase();
  });
  if (result.status.succeeded()) impl->absent = saved;
  return result;
}

BattleResult BattleEngine::returnPlayer(EntityId playerId) {
  if (!impl->absent || impl->absent->id != playerId ||
      impl->state.phase != BattlePhase::PlayerTurn) {
    return impl->failure({BattleError::InvalidPlayer, "该角色未退场或战斗已结束。"});
  }
  auto result = impl->resolve([saved = *impl->absent](Resolution &pending) {
    auto &player = pending.state.players[saved.id - 1];
    player.unit.hp = saved.hp;
    // A missed round grants neither a fresh hand nor a second turn.
    if (pending.state.round != saved.round) player.turnEnded = true;
    pending.resumePlayerPhase();
  });
  if (result.status.succeeded()) impl->absent.reset();
  return result;
}

const BattleState &BattleEngine::getState() const noexcept {
  return impl->state;
}

const std::vector<BattleEvent> &BattleEngine::getLog() const noexcept {
  return impl->log;
}

BattleState BattleEngine::getSnapshot() const { return impl->state; }

const ContentRegistry &BattleEngine::getContent() const noexcept {
  return impl->content;
}

bool BattleEngine::isFinished() const noexcept {
  return impl->state.phase == BattlePhase::Finished;
}

} // namespace battle
