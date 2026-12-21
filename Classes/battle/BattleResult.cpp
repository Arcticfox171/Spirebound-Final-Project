#include "BattleResult.h"

namespace battle {

bool ValidationResult::succeeded() const noexcept {
    return error == BattleError::None;
}

}  // namespace battle
