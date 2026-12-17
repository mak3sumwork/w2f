// The W2F game server: a standalone WebSocket server that hosts one lobby and one match at a time.
//
//   w2f_server [--port 7777] [--bind 0.0.0.0] [--players 8] [--bots N] [--data DIR] [--seed N] [--autosave FILE] [--fast] [--max-connections N]
//
// Clients connect with a WebSocket (ws://host:port/), are given a seat, and when the last human seat fills the match starts by itself.
// `--bots 7` makes 7 of the seats AI players: one person can then play a whole match alone (the last N seats are the bots).
// `--queue` makes it a matchmaking server instead: it runs many matches at once and players queue for them from the client's home screen
// ({"action":"queue","mode":"bots"} = you + AI players at once; "normal" = wait for other players, AI players fill the empty seats after
// --fill-seconds). See net/include/w2f/net/QueueServer.h.
// The protocol is documented in docs/network-protocol.md.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <random>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

#include "w2f/ChampionLoader.h"
#include "w2f/V2Combat.h"
#include "w2f/V2Data.h"
#include "w2f/net/GameServer.h"
#include "w2f/net/QueueServer.h"
#include "w2f/net/ResumeFile.h"
#include "w2f/net/TcpServer.h"

#ifndef _WIN32
#include <sys/resource.h>
#endif

#ifndef W2F_DATA_DIR
#define W2F_DATA_DIR "data"
#endif

using namespace w2f;
using namespace w2f::net;

namespace {

std::atomic<bool> g_stop{false};
void OnSignal(int) { g_stop.store(true); }

struct Options {
    std::uint16_t port = 7777;
    std::string bind = "0.0.0.0";
    int players = kMaxPlayers;
    int bots = 0;        // AI seats (the last ones); the lobby waits for players - bots humans
    std::string dataDir = W2F_DATA_DIR;
    std::uint64_t seed = 0;
    std::string autosave;
    std::string resume;  // restart from an autosave (see --autosave): FILE and FILE.seats
    std::string joinCode;   // a private server: connections must bring ?code=...
    bool giveItems = false;   // development: seat 0 gets four item components (Sword, Bow, Vest, Sword) once the match runs, to try equipping and combining
    bool fast = false;   // development: much shorter phases, so a client can be tried against a whole match in minutes
    bool queue = false;  // matchmaking: many matches at once, players queue from the client (QueueServer)
    int fillSeconds = 30;   // --queue: a normal queue starts with AI players in the empty seats after this long
    std::string accounts;   // --queue --accounts FILE: player accounts (log in, profile, match history, friends, ranked) kept in FILE
    bool oldEngine = false;   // --old-engine: the pre-v2 roster and combat engine (data/champions.json ...)
    int maxConnections = 0;   // open sockets at once; 0 = the default: 4096 for --queue (64 matches x 8 seats and the players on their home screens), 64 for one lobby
};

bool ParseArgs(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a value\n", name); return nullptr; }
            return argv[++i];
        };
        const char* v = nullptr;
        if (a == "--port") { if (!(v = value("--port"))) return false; o.port = static_cast<std::uint16_t>(std::strtoul(v, nullptr, 10)); }
        else if (a == "--bind") { if (!(v = value("--bind"))) return false; o.bind = v; }
        else if (a == "--players") { if (!(v = value("--players"))) return false; o.players = std::atoi(v); }
        else if (a == "--bots") { if (!(v = value("--bots"))) return false; o.bots = std::atoi(v); }
        else if (a == "--data") { if (!(v = value("--data"))) return false; o.dataDir = v; }
        else if (a == "--seed") { if (!(v = value("--seed"))) return false; o.seed = std::strtoull(v, nullptr, 10); }
        else if (a == "--fast") { o.fast = true; }
        else if (a == "--old-engine") { o.oldEngine = true; }
        else if (a == "--queue") { o.queue = true; }
        else if (a == "--fill-seconds") { if (!(v = value("--fill-seconds"))) return false; o.fillSeconds = std::atoi(v); }
        else if (a == "--accounts") { if (!(v = value("--accounts"))) return false; o.accounts = v; }
        else if (a == "--give-items") { o.giveItems = true; }
        else if (a == "--resume") { if (!(v = value("--resume"))) return false; o.resume = v; }
        else if (a == "--join-code") { if (!(v = value("--join-code"))) return false; o.joinCode = v; }
        else if (a == "--autosave") { if (!(v = value("--autosave"))) return false; o.autosave = v; }
        else if (a == "--max-connections") { if (!(v = value("--max-connections"))) return false; o.maxConnections = std::atoi(v); }
        else {
            std::fprintf(stderr, "unknown option %s\nusage: w2f_server [--port N] [--bind ADDR] [--players 2..8] [--bots 0..players-1] [--data DIR] [--seed N] [--autosave FILE] [--resume FILE] [--join-code CODE] [--fast] [--old-engine] [--give-items] [--max-connections N] [--queue [--fill-seconds N] [--accounts FILE]]\n", a.c_str());
            return false;
        }
    }
    if (o.players < 2 || o.players > kMaxPlayers) { std::fprintf(stderr, "--players must be between 2 and %d\n", kMaxPlayers); return false; }
    if (o.queue && (o.bots != 0 || !o.resume.empty() || !o.autosave.empty())) { std::fprintf(stderr, "--queue decides the bots itself and has no autosave / resume\n"); return false; }
    if (!o.accounts.empty() && !o.queue) { std::fprintf(stderr, "--accounts needs --queue\n"); return false; }
    if (o.fillSeconds < 0) { std::fprintf(stderr, "--fill-seconds must be 0 or more\n"); return false; }
    if (o.maxConnections < 0 || o.maxConnections > 60000) { std::fprintf(stderr, "--max-connections must be between 1 and 60000\n"); return false; }
    if (o.maxConnections == 0) o.maxConnections = o.queue ? 4096 : 64;
    if (o.bots < 0 || o.bots > o.players - 1) { std::fprintf(stderr, "--bots must be between 0 and %d (at least one seat has to be a human)\n", o.players - 1); return false; }
    return true;
}

// Passes everything through to the GameServer and logs the connection life cycle (never the tokens).
class LoggingHandler : public IServerHandler {
public:
    explicit LoggingHandler(GameServer& game) : game_(game) {}
    void OnConnect(ConnectionId id, std::string_view token, std::uint64_t now) override {
        game_.OnConnect(id, token, now);
        std::printf("[conn %llu] connected%s  (%d/%d seats, %s)\n", static_cast<unsigned long long>(id), token.empty() ? "" : " with a reconnect token",
                    game_.connectedPlayers(), game_.seats(), Describe());
    }
    void OnMessage(ConnectionId id, std::string_view text, std::uint64_t now) override {
        if (giveItems && game_.match() != nullptr) {   // --give-items (development only)
            giveItems = false;
            PlayerState* p = const_cast<MatchManager*>(game_.match())->PlayersMutable().Get(0);
            for (ItemId item : {3u, 5u, 4u, 3u}) p->AddItemToBag(item);
        }
        game_.OnMessage(id, text, now);
    }
    bool giveItems = false;
    void OnDisconnect(ConnectionId id) override {
        game_.OnDisconnect(id);
        std::printf("[conn %llu] disconnected  (%d/%d seats, %s)\n", static_cast<unsigned long long>(id), game_.connectedPlayers(), game_.seats(), Describe());
    }
private:
    const char* Describe() const {
        switch (game_.state()) {
            case GameServer::State::Lobby: return "lobby";
            case GameServer::State::Running: return "match running";
            case GameServer::State::Finished: return "match finished";
        }
        return "?";
    }
    GameServer& game_;
};

// The queue server's connection log (never the tokens).
class QueueLogging : public IServerHandler {
public:
    explicit QueueLogging(QueueServer& hub) : hub_(hub) {}
    void OnConnect(ConnectionId id, std::string_view token, std::uint64_t now) override {
        hub_.OnConnect(id, token, now);
        std::printf("[conn %llu] connected%s  (%d online)\n", static_cast<unsigned long long>(id), hub_.MatchOf(id) != nullptr ? ", back into its match" : "", hub_.online());
        std::fflush(stdout);
    }
    void OnMessage(ConnectionId id, std::string_view text, std::uint64_t now) override { hub_.OnMessage(id, text, now); }
    void OnDisconnect(ConnectionId id) override {
        hub_.OnDisconnect(id);
        std::printf("[conn %llu] disconnected  (%d online)\n", static_cast<unsigned long long>(id), hub_.online());
        std::fflush(stdout);
    }
private:
    QueueServer& hub_;
};

// Write-then-rename, so a crash mid-write never leaves a torn file.
void WriteFileAtomically(const std::string& path, const std::vector<std::uint8_t>& bytes) {
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) { std::fprintf(stderr, "autosave: cannot write %s\n", temp.c_str()); return; }
    }
#ifdef _WIN32
    std::remove(path.c_str());   // (rename does not replace an existing file on Windows; this leaves a tiny window without the old file)
#endif
    if (std::rename(temp.c_str(), path.c_str()) != 0) std::fprintf(stderr, "autosave: cannot rename %s\n", temp.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!ParseArgs(argc, argv, opt)) return 2;

    // ---- game data: a bad file stops the server with the exact location of the mistake ----
    std::string error;
    // v2 (default): the roster, traits, creep rounds and fights come from data/v2 (the v2 engine, V2Combat.h). Items are still the
    // old items.json until A3 ports the v2 items into the match.
    auto items = LoadItemDatabaseFromFile(opt.dataDir + "/items.json", &error);
    if (!items) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }
    std::unique_ptr<v2::Data> v2data;
    V2Catalog catalog;
    std::unique_ptr<ChampionDatabase> champions;
    std::unique_ptr<TraitDatabase> traits;
    std::unique_ptr<EncounterDatabase> encounters;
    if (!opt.oldEngine) {
        v2data = v2::LoadData(opt.dataDir + "/v2", &error);
        if (!v2data || !BuildV2Catalog(*v2data, items.get(), catalog, &error)) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }
        champions = std::move(catalog.champions);
        traits = std::move(catalog.traits);
        encounters = std::move(catalog.encounters);
    } else {
        champions = LoadChampionDatabaseFromFile(opt.dataDir + "/champions.json", &error);
        if (!champions) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }
        traits = LoadTraitDatabaseFromFile(opt.dataDir + "/traits.json", &error);
        if (!traits || !ValidateChampionTraits(*champions, *traits, &error) || !ValidateItemTraits(*items, *traits, &error)) {
            std::fprintf(stderr, "Cannot start: %s\n", error.c_str());
            return 2;
        }
        encounters = LoadEncounterDatabaseFromFile(opt.dataDir + "/pve.json", champions.get(), items.get(), &error);
        if (!encounters) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }
    }
    auto motherNature = LoadMotherNatureDatabaseFromFile(opt.dataDir + "/mother_nature.json", items.get(), &error);
    if (!motherNature) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }

    // Display text is optional: a server without it still runs (clients then have no descriptions), but say so.
    auto text = TextTable::FromFile(opt.dataDir + "/text_en.json", &error);
    if (!text) std::fprintf(stderr, "Note: no display text (%s)\n", error.c_str());

    GameData data;
    data.champions = champions.get();
    data.items = items.get();
    data.traits = traits.get();
    data.encounters = encounters.get();
    data.motherNature = motherNature.get();
    data.text = text.get();
    data.v2 = v2data.get();
    if (opt.fast) {
        data.config.match.motherNatureTicks = Seconds(3);
        data.config.match.planningTicks = Seconds(4);
        data.config.match.combatTicks = Seconds(6);
        data.config.match.resolutionTicks = Seconds(1);
    }
    if (!data.config.Validate(&error)) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }

    GameServerConfig gsc;
    gsc.seats = opt.players;
    gsc.bots = opt.bots;
    gsc.seed = opt.seed;
    if (opt.fast) gsc.postMatchTicks = Seconds(3);

    TcpServerConfig tcfg;
    tcfg.joinCode = opt.joinCode;
    tcfg.bindAddress = opt.bind;
    tcfg.port = opt.port;
    tcfg.maxConnections = static_cast<std::size_t>(opt.maxConnections);
#ifndef _WIN32
    // demo 2.1: every socket is a file descriptor; macOS starts a process with a soft limit of 256, so raise it to what --max-connections needs
    rlimit files{};
    if (getrlimit(RLIMIT_NOFILE, &files) == 0) {
        const rlim_t want = static_cast<rlim_t>(opt.maxConnections) + 64;   // + the listening socket, the accounts file, stdio
        if (files.rlim_cur < want) {
            files.rlim_cur = files.rlim_max == RLIM_INFINITY ? want : std::min(want, files.rlim_max);
            setrlimit(RLIMIT_NOFILE, &files);
            if (getrlimit(RLIMIT_NOFILE, &files) == 0 && files.rlim_cur < want && files.rlim_cur > 64) tcfg.maxConnections = static_cast<std::size_t>(files.rlim_cur - 64);
        }
    }
#endif
    TcpServer tcp(tcfg);
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif
    std::signal(SIGINT, OnSignal);
    std::signal(SIGTERM, OnSignal);

    if (opt.queue) {
        QueueServerConfig qc;
        qc.match = gsc;
        qc.match.bots = 0;
        qc.fillMs = static_cast<long long>(opt.fillSeconds) * 1000;
        std::unique_ptr<AccountStore> accounts;
        std::unique_ptr<Progression> progression;
        if (!opt.accounts.empty()) {
            // (demo 2.0) coins, levels, missions and the store: data/progression.json. Optional: without it the client simply has no store.
            std::ifstream probe(opt.dataDir + "/progression.json");
            if (probe) {
                progression = Progression::FromFile(opt.dataDir + "/progression.json", &error);
                if (!progression) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }
                qc.progression = progression.get();
                std::printf("Progression: %zu store items, %zu missions\n", progression->store.size(), progression->missions.size());
            } else {
                std::fprintf(stderr, "Note: no %s/progression.json (no store, missions or coins)\n", opt.dataDir.c_str());
            }
            accounts = std::make_unique<AccountStore>(opt.accounts, [] {
                static std::random_device device;
                return (static_cast<std::uint64_t>(device()) << 32) ^ device();
            });
            if (!accounts->Load(&error) || !accounts->Save(&error)) { std::fprintf(stderr, "Accounts: %s\n", error.c_str()); return 2; }
            std::printf("Accounts: %d in %s\n", accounts->size(), opt.accounts.c_str());
            qc.accounts = accounts.get();
            qc.passwordChecksPerTick = 2;   // (demo 2.1) a login storm waits its turn instead of freezing the matches
            qc.wallClockMs = [] { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()); };
        }
        QueueServer hub(qc, data, tcp);
        QueueLogging logging(hub);
        tcp.SetHandler(&logging);
        if (!tcp.Listen(&error)) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }
        std::printf("W2F queue server listening on %s:%u  (%d seats per match, normal queue fills with bots after %d s, %zu champions, %zu items, up to %zu connections)\n", opt.bind.c_str(),
                    static_cast<unsigned>(tcp.port()), gsc.seats, opt.fillSeconds, champions->All().size(), items->All().size(), tcfg.maxConnections);
        std::fflush(stdout);
        int lastMatches = 0;
        RunServerLoop(tcp, [&](std::uint64_t nowMs) {
            hub.Tick(nowMs);
            if (hub.matches() != lastMatches) {
                lastMatches = hub.matches();
                std::printf("[queue] %d match(es) running, %d online\n", lastMatches, hub.online());
                std::fflush(stdout);
            }
        }, g_stop);
        std::printf("W2F server stopped\n");
        return 0;
    }

    GameServer game(gsc, data, tcp);
    if (!opt.resume.empty() && opt.autosave.empty()) opt.autosave = opt.resume;   // (a resumed server keeps saving where it was resumed from)
    if (!opt.autosave.empty()) {
        game.SetSnapshotSink([&](int round, const std::vector<std::uint8_t>& bytes, const std::string& seatsJson) {
            const std::vector<std::uint8_t> file = PackResumeFile(bytes, seatsJson);   // snapshot + seats in ONE file, renamed into place: never half-written
            WriteFileAtomically(opt.autosave, file);
            std::printf("[autosave] round %d: %zu bytes -> %s\n", round, file.size(), opt.autosave.c_str());
        });
    }
    game.SetMatchFinishedHandler([&] {   // a finished match must never be resumed: forget the restart point
        if (!opt.autosave.empty() && std::remove(opt.autosave.c_str()) == 0) std::printf("[autosave] the match is over: removed %s\n", opt.autosave.c_str());
    });
    if (!opt.resume.empty()) {
        std::ifstream in(opt.resume, std::ios::binary);
        const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::vector<std::uint8_t> snapshot;
        std::string seatsJson;
        if (!in || !UnpackResumeFile(file, snapshot, seatsJson, &error) || !game.Resume(snapshot, seatsJson, &error)) {
            std::fprintf(stderr, "Cannot resume from %s: %s\n", opt.resume.c_str(), error.c_str());
            return 2;
        }
        std::printf("Resumed the match from %s (round %d): the players reconnect with their tokens\n", opt.resume.c_str(), game.match() != nullptr ? game.match()->Round() : 0);
        if (opt.autosave.empty()) opt.autosave = opt.resume;   // keep saving to the same file
    }
    LoggingHandler logging(game);
    logging.giveItems = opt.giveItems;
    tcp.SetHandler(&logging);
    if (!tcp.Listen(&error)) { std::fprintf(stderr, "Cannot start: %s\n", error.c_str()); return 2; }

    std::printf("W2F server listening on %s:%u  (%d players per match, %d of them bots, %zu champions, %zu items, %zu encounters)\n", opt.bind.c_str(),
                static_cast<unsigned>(tcp.port()), opt.players, opt.bots, champions->All().size(), items->All().size(), encounters->All().size());
    std::fflush(stdout);
    RunServerLoop(tcp, game, g_stop);
    std::printf("W2F server stopped\n");
    return 0;
}
