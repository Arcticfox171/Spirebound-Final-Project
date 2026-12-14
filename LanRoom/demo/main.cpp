#include "PracticeBattle.h"

#include <chrono>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <mutex>
#include <thread>

namespace {
void show(const lan::Session& session) {
    const auto& state = session.state();
    std::cout << "ROOM " << lan::phaseName(state.phase) << " rev=" << state.revision;
    for (int i = 0; i < 2; ++i) {
        const auto& player = state.players[i];
        std::cout << " P" << i + 1 << "=";
        if (i == 1 && state.phase == lan::Phase::Waiting) std::cout << "empty";
        else std::cout << (player.character.empty() ? "-" : player.character)
                       << (player.ready ? "/ready" : "/idle");
    }
    std::cout << std::endl;
    if (!state.battleView.empty()) std::cout << "BATTLE " << state.battleView << std::endl;
}

void handle(lan::Session& session, const std::string& line) {
    if (line == "status") show(session);
    else if (line.compare(0, 5, "pick ") == 0) session.selectCharacter(line.substr(5));
    else if (line == "ready") session.setReady(true);
    else if (line == "unready") session.setReady(false);
    else if (line == "start") session.startBattle();
    else if (line == "end" || line.compare(0, 5, "play ") == 0) session.act(line);
    else std::cout << "Commands: pick A | pick B | ready | unready | start | "
                      "play <id> enemy | end | status | quit" << std::endl;
}

int run(bool host, const std::string& ip, std::uint16_t port) {
    demo::PracticeBattle battle;
    lan::Session session(demo::settings());
    if (!(host ? session.host(port, battle) : session.join(ip, port))) {
        std::cerr << "ERROR " << session.takeNotice() << std::endl;
        return 1;
    }
    std::cout << (host ? "P1 HOST " : "P2 GUEST ") << "port=" << session.port() << std::endl;
    handle(session, "help");
    show(session);

    // Only this loop calls Session. The console reader may block on getline.
    std::mutex mutex;
    std::deque<std::string> pending;
    bool stop = false;
    std::thread reader([&] {
        std::string line;
        while (std::getline(std::cin, line)) {
            if (line == "quit") break;
            std::lock_guard<std::mutex> lock(mutex);
            pending.push_back(line);
        }
        std::lock_guard<std::mutex> lock(mutex);
        stop = true;
    });
    for (;;) {
        std::string command;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (stop && pending.empty()) break;
            if (!pending.empty()) {
                command = std::move(pending.front());
                pending.pop_front();
            }
        }
        const auto revision = session.state().revision;
        const auto phase = session.state().phase;
        if (!command.empty()) handle(session, command);
        session.poll();
        if (session.state().revision != revision || session.state().phase != phase) show(session);
        const auto notice = session.takeNotice();
        if (!notice.empty()) std::cout << "NOTICE " << notice << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    session.leave();
    reader.join();
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    const bool host = argc >= 2 && std::string(argv[1]) == "host";
    const bool guest = argc >= 3 && std::string(argv[1]) == "join";
    const int index = host ? 2 : 3;
    if ((!host && !guest) || argc > index + 1) {
        std::cerr << "Usage: lan_demo host [port] OR lan_demo join <IPv4> [port]\n";
        return 2;
    }
    const std::string value = argc > index ? argv[index] : "39527";
    if (value.empty() || value.size() > 5 || value.find_first_not_of("0123456789") != std::string::npos)
        return 2;
    const auto port = std::strtoul(value.c_str(), nullptr, 10);
    if ((!host && port == 0) || port > 65535) {
        std::cerr << "Invalid TCP port (1-65535, host 0 for automatic assignment)\n";
        return 2;
    }
    return run(host, guest ? argv[2] : "", static_cast<std::uint16_t>(port));
}
