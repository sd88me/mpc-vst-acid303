// The user's presets: kFavSlots named slots in <plugin folder>/acid303-presets.dat, shared by every project and every
// instance. A change re-reads the file, edits one slot and writes it back (.tmp + rename) under a process-wide lock, so
// two instances do not undo each other's saves. Never on the audio thread.
//
// The file: "A303PRESETS 1", then one line per used slot: slot <TAB> name <TAB> "key=value;..." (units and labels).
#pragma once

#include "params.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <vector>

struct UserPreset
{
    std::string name, state; // an empty state: a free slot
    bool used() const { return !state.empty(); }
};

class UserPresets
{
public:
    static std::mutex& lock() // (never destroyed: static destructors are trouble in a plugin)
    {
        static std::mutex& m = *new std::mutex;
        return m;
    }

    std::vector<UserPreset> slots = std::vector<UserPreset>((size_t)kFavSlots);

    void open(const std::string& path) { path_ = path; }

    // Changes when the file does.
    unsigned long long stamp() const
    {
        struct stat s;
        if (path_.empty() || stat(path_.c_str(), &s) != 0) return 0;
        return (unsigned long long)s.st_mtim.tv_sec * 1000000007ull + (unsigned long long)s.st_mtim.tv_nsec + (unsigned long long)s.st_size * 31ull;
    }

    // With lock() held. A missing file is no presets; a line that does not parse is skipped.
    void load()
    {
        slots.assign((size_t)kFavSlots, UserPreset());
        std::ifstream f(path_.c_str(), std::ios::binary);
        std::string line;
        if (!f || !readLine(f, line) || line != kMagic) return;
        while (readLine(f, line))
        {
            const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos) continue;
            char* end = nullptr;
            const long slot = std::strtol(line.c_str(), &end, 10);
            if (end != line.c_str() + a || slot < 0 || slot >= kFavSlots) continue;
            UserPreset p;
            p.name = clean(line.substr(a + 1, b - a - 1));
            p.state = line.substr(b + 1);
            if (p.state.find('=') == std::string::npos) continue;
            slots[(size_t)slot] = p;
        }
    }

    // With lock() held.
    bool save() const
    {
        if (path_.empty()) return false;
        const std::string tmp = path_ + ".tmp";
        {
            std::ofstream f(tmp.c_str(), std::ios::binary | std::ios::trunc);
            if (!f) return false;
            f << kMagic << '\n';
            for (int i = 0; i < kFavSlots; ++i)
                if (slots[(size_t)i].used()) f << i << '\t' << slots[(size_t)i].name << '\t' << slots[(size_t)i].state << '\n';
            if (!f.flush()) return false;
        }
        return std::rename(tmp.c_str(), path_.c_str()) == 0;
    }

    // Printable ASCII, no longer than the keyboard makes them.
    static std::string clean(const std::string& s)
    {
        std::string out;
        for (char c : s)
            if (c >= 32 && c < 127 && (int)out.size() < kFavNameMax) out += c;
        return out;
    }

private:
    static constexpr const char* kMagic = "A303PRESETS 1";
    static constexpr size_t kLineMax = 2048;

    static bool readLine(std::ifstream& f, std::string& out) // a longer line reads as an empty one
    {
        out.clear();
        bool any = false, over = false;
        for (int c = f.get(); c != EOF; c = f.get())
        {
            any = true;
            if (c == '\n') break;
            if (out.size() < kLineMax) out += (char)c;
            else over = true;
        }
        if (over) out.clear();
        return any;
    }

    std::string path_;
};
