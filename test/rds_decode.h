#pragma once
// Gedeelde RDS-testdecoder: bitstroom -> groepen -> PS/RT/PTY/klok. Alleen voor tests.
#include <cstdint>
#include <string>
#include <vector>
#include "../Source/RdsEncoder.h"

using bp::RdsEncoder;

struct Decoded { std::string ps = "        ", rt; bool ok = false; int pi = -1, pty = -1, mjd = -1, hour = -1, min = -1, groups = 0, badBlocks = 0; bool tp = false, ms = false, stereoFlag = false; };

inline Decoded decodeBits (const std::vector<int>& bits)
{
    Decoded d; const std::uint16_t offs[4] = { RdsEncoder::offA, RdsEncoder::offB, RdsEncoder::offC, RdsEncoder::offD };
    auto blockOk = [&] (size_t pos, int which, std::uint16_t& info)
    {
        if (pos + 26 > bits.size()) return false;
        std::uint32_t w = 0; for (int i = 0; i < 26; ++i) w = (w << 1) | (std::uint32_t) bits[pos + (size_t) i];
        info = (std::uint16_t) (w >> 10);
        const std::uint32_t chk = w & 0x3FF;
        const std::uint32_t want = RdsEncoder::crc10 (info) ^ offs[which];
        const std::uint32_t wantCp = RdsEncoder::crc10 (info) ^ RdsEncoder::offCp;
        return chk == want || (which == 2 && chk == wantCp);
    };
    size_t start = 0; bool found = false;
    for (size_t p = 0; p < 104 && ! found; ++p)
    {
        std::uint16_t x; bool all = true;
        for (int g = 0; g < 3 && all; ++g) for (int b = 0; b < 4; ++b) if (! blockOk (p + (size_t) (g * 104 + b * 26), b, x)) { all = false; break; }
        if (all) { start = p; found = true; }
    }
    if (! found) return d;
    for (size_t pos = start; pos + 104 <= bits.size(); pos += 104)
    {
        std::uint16_t inf[4]; bool good = true;
        for (int b = 0; b < 4; ++b) if (! blockOk (pos + (size_t) (b * 26), b, inf[b])) good = false;
        if (! good) { ++d.badBlocks; continue; }
        ++d.groups; d.pi = inf[0]; d.pty = (inf[1] >> 5) & 31; d.tp = (inf[1] >> 10) & 1;
        const int type = inf[1] >> 12;
        if (type == 0) { const int a = inf[1] & 3; d.ps[(size_t) (2 * a)] = (char) (inf[3] >> 8); d.ps[(size_t) (2 * a + 1)] = (char) (inf[3] & 0xFF); d.ms = (inf[1] >> 3) & 1; if (a == 3) d.stereoFlag = (inf[1] >> 2) & 1; }
        else if (type == 2)
        {
            const int a = inf[1] & 15; if (d.rt.size() < (size_t) (4 * a + 4)) d.rt.resize ((size_t) (4 * a + 4), ' ');
            d.rt[(size_t) (4 * a)] = (char) (inf[2] >> 8); d.rt[(size_t) (4 * a + 1)] = (char) (inf[2] & 0xFF);
            d.rt[(size_t) (4 * a + 2)] = (char) (inf[3] >> 8); d.rt[(size_t) (4 * a + 3)] = (char) (inf[3] & 0xFF);
        }
        else if (type == 4) { d.mjd = ((inf[1] & 3) << 15) | (inf[2] >> 1); d.hour = ((inf[2] & 1) << 4) | (inf[3] >> 12); d.min = (inf[3] >> 6) & 63; }
    }
    d.ok = d.groups > 0; return d;
}
inline std::string cutRt (std::string s) { const auto p = s.find ('\r'); return p == std::string::npos ? s : s.substr (0, p); }

