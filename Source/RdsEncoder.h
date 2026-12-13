#pragma once
// RDS-encoder (IEC 62106 / EN 50067): groepen 0A (PS, flags), 2A (RadioText), 4A (kloktijd).
// Levert de ongecodeerde informatiebits (groepen van 4 blokken x 26 bits, incl. checkword + offset).
// Differentiele codering, biphase-vorming en 57 kHz-modulatie gebeuren in FmProcessor.
// Geen JUCE-afhankelijkheid. Niet thread-safe: aanroeper zorgt voor vergrendeling.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace bp
{
class RdsEncoder
{
public:
    struct Settings
    {
        std::uint16_t pi = 0x8000;
        std::string ps = "RADIO", rt;       // PS max 8, RT max 64 tekens (ASCII)
        int pty = 10;
        bool tp = false, ta = false, ms = true, stereo = true, compressed = false, ct = true;
    };

    RdsEncoder() { applyText(); }

    void setSettings (const Settings& s)
    {
        const bool rtChanged = s.rt != settings.rt;
        settings = s;
        applyText();
        if (rtChanged) rtAB ^= 1;   // A/B-vlag wisselt zodat ontvangers de tekst wissen
    }
    // Wisselt de instellingen om zonder te kopieren/alloceren (veilig vanaf de audio-thread).
    void swapSettings (Settings& other) noexcept
    {
        const bool rtChanged = other.rt != settings.rt;
        std::swap (settings, other);
        applyText();
        if (rtChanged) rtAB ^= 1;
    }
    // Alleen getallen/vlaggen aanpassen, zonder allocatie.
    void setFlags (int pty, bool tp, bool ta, bool ms, bool stereo, bool ct) noexcept
    {
        settings.pty = pty; settings.tp = tp; settings.ta = ta; settings.ms = ms; settings.stereo = stereo; settings.ct = ct;
    }
    const Settings& getSettings() const noexcept { return settings; }

    // Kloktijd (UTC) voor groep 4A; roept een 4A-groep op bij de eerstvolgende gelegenheid.
    void setClock (int mjd, int hour, int minute, int offsetHalfHours)
    {
        clockMjd = mjd; clockHour = hour; clockMin = minute; clockOffset = offsetHalfHours;
        ctPending = settings.ct;
    }

    int nextBit() noexcept
    {
        if (bitPos >= 104) { buildGroup(); bitPos = 0; }
        return bits[(size_t) bitPos++];
    }

    // --- publiek voor tests ---
    static constexpr std::uint16_t offA = 0x0FC, offB = 0x198, offC = 0x168, offCp = 0x350, offD = 0x1B4;

    static std::uint32_t crc10 (std::uint16_t info) noexcept
    {
        std::uint32_t reg = 0;
        for (int i = 15; i >= 0; --i)
        {
            const std::uint32_t fb = ((reg >> 9) & 1u) ^ ((info >> i) & 1u);
            reg = (reg << 1) & 0x3FFu;
            if (fb) reg ^= 0x1B9u;       // x^8 + x^7 + x^5 + x^4 + x^3 + 1
        }
        return reg;
    }

    static std::uint32_t block26 (std::uint16_t info, std::uint16_t offset) noexcept
    {
        return ((std::uint32_t) info << 10) | (crc10 (info) ^ offset);
    }

    const std::array<std::uint8_t, 104>& lastGroupBits() const noexcept { return bits; }

private:
    void applyText()
    {
        psBuf.fill (' ');
        for (size_t i = 0; i < 8 && i < settings.ps.size(); ++i) psBuf[i] = clean (settings.ps[i]);
        rtBuf.fill (' ');
        rtLen = (int) std::min<size_t> (64, settings.rt.size());
        for (int i = 0; i < rtLen; ++i) rtBuf[(size_t) i] = clean (settings.rt[(size_t) i]);
        if (rtLen < 64 && rtLen > 0) rtBuf[(size_t) rtLen] = 0x0D;   // einde-van-tekst
        rtSegments = rtLen == 0 ? 0 : std::min (16, (rtLen + (rtLen < 64 ? 1 : 0) + 3) / 4);
        if (rtAddr >= std::max (1, rtSegments)) rtAddr = 0;
    }
    static char clean (char c) { return (c >= 0x20 && c < 0x7F) ? c : '?'; }

    void buildGroup() noexcept
    {
        std::uint16_t info[4]; std::uint16_t offC_ = offC;
        const int tp = settings.tp ? 1 : 0, pty = settings.pty & 31;

        if (ctPending && settings.ct)
        {
            ctPending = false;
            const int mjd = clockMjd, sign = clockOffset < 0 ? 1 : 0, off = std::abs (clockOffset) & 31;
            info[0] = settings.pi;
            info[1] = (std::uint16_t) ((4 << 12) | (tp << 10) | (pty << 5) | ((mjd >> 15) & 3));
            info[2] = (std::uint16_t) (((mjd & 0x7FFF) << 1) | ((clockHour >> 4) & 1));
            info[3] = (std::uint16_t) (((clockHour & 15) << 12) | ((clockMin & 63) << 6) | (sign << 5) | off);
        }
        else if (rtSegments > 0 && (groupCounter & 1))
        {
            const int a = rtAddr;
            info[0] = settings.pi;
            info[1] = (std::uint16_t) ((2 << 12) | (tp << 10) | (pty << 5) | (rtAB << 4) | a);
            info[2] = (std::uint16_t) ((rtBuf[(size_t) (4 * a)] << 8) | rtBuf[(size_t) (4 * a + 1)]);
            info[3] = (std::uint16_t) ((rtBuf[(size_t) (4 * a + 2)] << 8) | rtBuf[(size_t) (4 * a + 3)]);
            rtAddr = (rtAddr + 1) % rtSegments;
        }
        else
        {
            const int a = psAddr;
            const int di = a == 0 ? 0 : a == 1 ? (settings.compressed ? 1 : 0) : a == 2 ? 0 : (settings.stereo ? 1 : 0);
            info[0] = settings.pi;
            info[1] = (std::uint16_t) ((0 << 12) | (tp << 10) | (pty << 5) | ((settings.ta ? 1 : 0) << 4)
                                       | ((settings.ms ? 1 : 0) << 3) | (di << 2) | a);
            info[2] = 0xE0CD;   // geen alternatieve frequenties (0 AF) + vulcode
            info[3] = (std::uint16_t) ((psBuf[(size_t) (2 * a)] << 8) | psBuf[(size_t) (2 * a + 1)]);
            psAddr = (psAddr + 1) & 3;
        }
        ++groupCounter;

        const std::uint16_t offs[4] = { offA, offB, offC_, offD };
        int k = 0;
        for (int b = 0; b < 4; ++b)
        {
            const std::uint32_t w = block26 (info[b], offs[b]);
            for (int i = 25; i >= 0; --i) bits[(size_t) k++] = (std::uint8_t) ((w >> i) & 1u);
        }
    }

    Settings settings;
    std::array<char, 8> psBuf {};
    std::array<char, 64> rtBuf {};
    int rtLen = 0, rtSegments = 0, rtAddr = 0, psAddr = 0, rtAB = 0, groupCounter = 0;
    bool ctPending = false;
    int clockMjd = 0, clockHour = 0, clockMin = 0, clockOffset = 0;
    std::array<std::uint8_t, 104> bits {};
    int bitPos = 104;
};
} // namespace bp
