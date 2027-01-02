// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up game.exe host on loopback for a NetGame (apps/d2d/netgame.hpp): it puts the player in the game, then says what
// the test gives it and hears what d2d answers. The code lengths and sizes are made up too: not game.exe's table.
#pragma once

#include "netgame.hpp"

#include <d2gs/c2s.hpp>
#include <d2gs/exe_tables.hpp>
#include <d2gs/frame.hpp>
#include <d2gs/huffman.hpp>
#include <d2gs/wire.hpp>
#include <join.hpp>
#include <tcp.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace d2d::test {

using Packet = std::vector<std::uint8_t>;

class JoinedHost {
public:
    static constexpr std::uint32_t kSelf = 7;   // our player's unit id
    std::unique_ptr<NetGame> game;

    explicit JoinedHost(const std::filesystem::path& log_path, const d2d::d2s::ItemTables* item_tables = nullptr) {
        namespace d2gs = d2d::net::d2gs;
        d2gs::ExeTables tables;
        tables.lengths.fill(8);
        for (const auto& [id, size] : { std::pair{ 0x02, 1 }, std::pair{ 0x04, 1 }, std::pair{ 0x0c, 9 }, std::pair{ 0x15, 11 }, std::pair{ 0x18, 15 },
                                        std::pair{ 0x59, 26 }, std::pair{ kMark, 2 }, std::pair{ 0x5b, 36 }, std::pair{ 0x7a, 13 }, std::pair{ 0x8c, 11 }, std::pair{ 0x8f, 33 },
                                        std::pair{ 0x95, 13 }, std::pair{ 0x96, 9 }, std::pair{ 0xab, 7 }, std::pair{ 0xaf, -1 } })
            tables.s2c_sizes[std::size_t(id)] = size;
        for (const int variable : { 0x16, 0x3e, 0x9c, 0x9d, 0xb3 }) tables.s2c_sizes[std::size_t(variable)] = -1;
        const auto built = d2gs::Huffman::build(tables.lengths);
        if (!built) throw std::runtime_error("no code");
        code.emplace(*built);
        std::vector<std::uint8_t> save(600, 0);
        save[0] = 0x55; save[1] = 0xaa; save[2] = 0x55; save[3] = 0xaa;
        save[0x14] = 'T'; save[0x15] = 'o';
        auto session = d2d::net::JoinSession::create(tables, std::move(save));
        if (!session) throw std::runtime_error(session.error());
        std::random_device pick;
        for (int tries = 0; tries < 20 && !host; ++tries) {   // in use, or reserved by Windows
            const auto port = std::uint16_t(20000 + pick() % 20000);
            auto listener = d2d::net::TcpListener::listen(port, "127.0.0.1");
            if (!listener) continue;
            auto client = d2d::net::TcpConnection::connect("127.0.0.1", port, 2000);
            auto accepted = listener->accept(2000);
            if (!client || !accepted || !*accepted) continue;
            host.emplace(std::move(**accepted));
            game = NetGame::over(std::move(*session), std::move(*client), log_path, item_tables);
        }
        if (!game) throw std::runtime_error("no loopback connection");
        send({ 0xaf, 0x01 });
        pump_until([&] { return game->session.state() == d2d::net::JoinState::Uploading; });
        say({ 0x02 });
        Packet assigned(26, 0);
        assigned[0] = 0x59;
        assigned[1] = std::uint8_t(kSelf);
        assigned[6] = 'T'; assigned[7] = 'o';
        say(assigned);
        say({ 0x04 });
        if (game->session.state() != d2d::net::JoinState::InGame || game->self_id != kSelf) throw std::runtime_error("not in the game");
        static_cast<void>(heard());   // the join's own
    }

    // One S->C packet: sent, and the NetGame pumped till it has read it (and the mark after it).
    void say(const Packet& packet) {
        for (const auto& payload : { packet, Packet{ kMark, 1 } }) {
            const auto frame = d2d::net::d2gs::encode_frame(*code, payload);
            if (!frame) throw std::runtime_error("no frame");
            send(*frame);
        }
        pump_until([&] { return game->movie == 1; });
        game->movie = -1;
    }

    // The C->S bytes since the last call (they go out plain), up to a mark sent after them.
    auto heard() -> Packet {
        ++marked;
        game->interact(2, marked);
        const auto mark = d2d::net::d2gs::c2s::interact(2, marked);
        Packet all;
        while (all.size() < mark.size() || !std::equal(mark.begin(), mark.end(), all.end() - std::ptrdiff_t(mark.size()))) {
            const auto some = host->receive(5000);
            if (!some || some->empty()) throw std::runtime_error("nothing heard from d2d");
            all.insert(all.end(), some->begin(), some->end());
        }
        all.resize(all.size() - mark.size());
        return all;
    }

private:
    static constexpr int kMark = 0x61;   // a cinematic: it only sets NetGame::movie

    void send(const Packet& bytes) {
        if (!host->send(bytes)) throw std::runtime_error("the host couldn't send");
    }
    template <class Done>
    void pump_until(Done done) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!done()) {
            if (std::chrono::steady_clock::now() > until) throw std::runtime_error("the packet wasn't read");
            game->pump(NetGame::steady_now(), 0);
        }
    }

    std::uint32_t marked = 0x70000000;
    std::optional<d2d::net::d2gs::Huffman> code;
    std::optional<d2d::net::TcpConnection> host;
};

}  // namespace d2d::test
