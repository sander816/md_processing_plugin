#pragma once
// Eigen look & feel en meter-componenten.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace bp::ui
{
inline const juce::Colour bg        { 0xff0d0f13 };
inline const juce::Colour panel     { 0xff161a21 };
inline const juce::Colour panelEdge { 0xff252b36 };
inline const juce::Colour track     { 0xff222833 };
inline const juce::Colour text      { 0xffdde2ea };
inline const juce::Colour dim       { 0xff7c8594 };
inline const juce::Colour green     { 0xff3ddc97 };
inline const juce::Colour yellow    { 0xffffd166 };
inline const juce::Colour amber     { 0xffffb703 };
inline const juce::Colour red       { 0xffff4d6d };

inline juce::Colour bandColour (int b)
{
    static const juce::Colour c[5] = { juce::Colour (0xff4cc9f0), juce::Colour (0xff4895ef),
                                       juce::Colour (0xff8b7cf6), juce::Colour (0xfff72585),
                                       juce::Colour (0xffff9e00) };
    return c[juce::jlimit (0, 4, b)];
}

// ---------------------------------------------------------------- look & feel
class ModernLnF : public juce::LookAndFeel_V4
{
public:
    ModernLnF()
    {
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::backgroundColourId, track);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, panelEdge);
        setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff4cc9f0));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
        setColour (juce::TextEditor::backgroundColourId, track);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, panelEdge);
        setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xfff72585));
        setColour (juce::CaretComponent::caretColourId, text);
        setColour (juce::TextButton::buttonColourId, track);
        setColour (juce::TextButton::textColourOffId, text);
    }

    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (11.5f)); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
        const float d = (float) juce::jmin (w, h) - 4.0f;
        const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;
        const float radius = d * 0.5f;
        const float lw = juce::jmax (2.5f, radius * 0.17f);
        const float arcR = radius - lw * 0.5f;
        const float angle = startAngle + pos * (endAngle - startAngle);

        juce::Path track_;
        track_.addCentredArc (cx, cy, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (track);
        g.strokePath (track_, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path val;
        val.addCentredArc (cx, cy, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (val, juce::PathStrokeType (lw + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float br = radius - lw * 1.7f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a4150), cx, cy - br,
                                                 juce::Colour (0xff1b1f27), cx, cy + br, false));
        g.fillEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f);
        g.setColour (panelEdge.brighter (0.3f));
        g.drawEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f, 1.0f);

        juce::Path p;
        p.addRoundedRectangle (-1.5f, -br + 2.0f, 3.0f, br * 0.5f, 1.5f);
        p.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
        g.setColour (accent.brighter (0.4f));
        g.fillPath (p);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hover, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        auto sw = r.removeFromLeft (40.0f).withSizeKeepingCentre (34.0f, 18.0f);
        const bool on = b.getToggleState();
        const auto accent = b.findColour (juce::ToggleButton::tickColourId);

        g.setColour (on ? accent.withAlpha (hover ? 1.0f : 0.9f) : panelEdge.brighter (hover ? 0.4f : 0.2f));
        g.fillRoundedRectangle (sw, 9.0f);
        const float kx = on ? sw.getRight() - 16.0f : sw.getX() + 2.0f;
        g.setColour (juce::Colours::white);
        g.fillEllipse (kx, sw.getY() + 2.0f, 14.0f, 14.0f);

        g.setColour (text);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c,
                               bool hover, bool down) override
    {
        auto col = c;
        if (down) col = col.brighter (0.25f); else if (hover) col = col.brighter (0.12f);
        g.setColour (col);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat().reduced (0.5f), 6.0f);
    }
};

// ---------------------------------------------------------------- level meter (stereo peak)
class LevelMeter : public juce::Component
{
public:
    static constexpr float minDb = -60.0f;

    void update (float peakLinL, float peakLinR)
    {
        const float in[2] = { peakLinL, peakLinR };
        for (int c = 0; c < 2; ++c)
        {
            const float db = juce::Decibels::gainToDecibels (in[c], -100.0f);
            level[c] = db > level[c] ? db : juce::jmax (db, level[c] - 1.2f);
            if (db >= hold[c]) { hold[c] = db; holdAge[c] = 0; }
            else if (++holdAge[c] > 45) hold[c] = juce::jmax (level[c], hold[c] - 0.8f);
        }
        repaint();
    }

    void setVertical (bool v) { orientation = v ? 1 : 0; }   // standaard: automatisch

    float getHoldDb() const noexcept { return juce::jmax (hold[0], hold[1]); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const bool vertical = orientation < 0 ? r.getHeight() >= r.getWidth() : orientation == 1;
        const float gap = 3.0f;
        juce::Rectangle<float> bars[2];

        if (vertical)
        {
            auto scale = r.removeFromRight (24.0f);
            g.setFont (juce::Font (juce::FontOptions (10.0f)));
            for (float db : { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f })
            {
                const float y = r.getBottom() - r.getHeight() * frac (db);
                g.setColour (dim);
                g.drawText (juce::String ((int) db), juce::Rectangle<float> (scale.getX() + 4.0f, y - 6.0f, scale.getWidth() - 4.0f, 12.0f),
                            juce::Justification::centredLeft);
            }
            const float bw = (r.getWidth() - gap) * 0.5f;
            bars[0] = r.removeFromLeft (bw); r.removeFromLeft (gap); bars[1] = r;
        }
        else
        {
            const float bh = (r.getHeight() - gap) * 0.5f;
            bars[0] = r.removeFromTop (bh); r.removeFromTop (gap); bars[1] = r;
        }
        for (int c = 0; c < 2; ++c) drawBar (g, bars[c], level[c], hold[c], vertical);
    }

private:
    static float frac (float db) { return juce::jlimit (0.0f, 1.0f, (db - minDb) / -minDb); }

    static void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float levelDb, float holdDb, bool vertical)
    {
        g.setColour (track);
        g.fillRoundedRectangle (r, 2.0f);

        juce::ColourGradient grad = vertical
            ? juce::ColourGradient (green, r.getX(), r.getBottom(), red, r.getX(), r.getY(), false)
            : juce::ColourGradient (green, r.getX(), r.getY(), red, r.getRight(), r.getY(), false);
        grad.addColour (0.70, yellow);
        grad.addColour (0.88, amber);
        g.setGradientFill (grad);

        g.saveState();
        g.reduceClipRegion (r.toNearestInt());
        const float f = frac (levelDb), fh = frac (holdDb);
        if (vertical)
        {
            g.fillRect (r.withTop (r.getBottom() - r.getHeight() * f));
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.fillRect (r.getX(), r.getBottom() - r.getHeight() * fh - 1.0f, r.getWidth(), 2.0f);
        }
        else
        {
            g.fillRect (r.withWidth (r.getWidth() * f));
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.fillRect (r.getX() + r.getWidth() * fh - 1.0f, r.getY(), 2.0f, r.getHeight());
        }
        g.restoreState();
    }

    float level[2] = { -100.0f, -100.0f }, hold[2] = { -100.0f, -100.0f };
    int holdAge[2] = { 0, 0 };
    int orientation = -1;
};

// ---------------------------------------------------------------- gain-reduction meter
class GrMeter : public juce::Component
{
public:
    void setRange (float db)        { range = db; }
    void setBipolar (bool b)        { bipolar = b; }
    void setShowText (bool t)       { showText = t; }
    void setAccent (juce::Colour c) { accent = c; }

    void setValueDb (float v)
    {
        disp += 0.45f * (v - disp);
        if (std::abs (disp - painted) > 0.02f) { painted = disp; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const bool vertical = r.getHeight() > r.getWidth();
        g.setColour (track);
        g.fillRoundedRectangle (r, 3.0f);

        g.saveState();
        juce::Path clip; clip.addRoundedRectangle (r, 3.0f);
        g.reduceClipRegion (clip);

        if (! bipolar)
        {
            const float a = juce::jlimit (0.0f, 1.0f, -disp / range);
            g.setColour (accent);
            g.fillRect (vertical ? r.withHeight (r.getHeight() * a) : r.withWidth (r.getWidth() * a));
        }
        else
        {
            const float v = juce::jlimit (-1.0f, 1.0f, disp / range);
            const float cx = r.getCentreX();
            g.setColour (v >= 0.0f ? green : amber);
            if (v >= 0.0f) g.fillRect (cx, r.getY(), r.getWidth() * 0.5f * v, r.getHeight());
            else           g.fillRect (cx + r.getWidth() * 0.5f * v, r.getY(), -r.getWidth() * 0.5f * v, r.getHeight());
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.fillRect (cx - 0.5f, r.getY(), 1.0f, r.getHeight());
        }
        g.restoreState();

        if (showText && ! vertical)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
            g.drawText ((bipolar && disp > 0.05f ? "+" : "") + juce::String (disp, 1) + " dB",
                        r, juce::Justification::centred);
        }
    }

private:
    float range = 12.0f, disp = 0.0f, painted = 1000.0f;
    bool bipolar = false, showText = false;
    juce::Colour accent { amber };
};

// ---------------------------------------------------------------- VU meter (naald)
class VuMeter : public juce::Component
{
public:
    static constexpr float referenceDbfs = -14.0f;   // 0 VU = -14 dBFS RMS

    void setLevelDb (float dbfs)
    {
        const float t = posFromVu (dbfs - referenceDbfs);
        disp += 0.35f * (t - disp);
        if (std::abs (disp - painted) > 0.0008f) { painted = disp; repaint(); }
    }

    static float posFromVu (float vu) { return juce::jlimit (0.0f, 1.0f, std::pow (10.0f, vu / 20.0f) / 1.4125f); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d222b), r.getX(), r.getY(),
                                                 juce::Colour (0xff0f1218), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

        const float R  = juce::jmin (r.getWidth() * 0.62f, r.getHeight() * 1.3f);
        const float cx = r.getCentreX();
        const float py = r.getY() + r.getHeight() * 0.14f + R;
        constexpr float halfA = 0.85f;
        auto pt = [&] (float rad, float pos)
        {
            const float a = (pos - 0.5f) * 2.0f * halfA;
            return juce::Point<float> (cx + rad * std::sin (a), py - rad * std::cos (a));
        };

        g.saveState();
        g.reduceClipRegion (r.toNearestInt());

        auto arc = [&] (float p0, float p1, juce::Colour c)
        {
            juce::Path p;
            for (int i = 0; i <= 40; ++i)
            {
                const auto q = pt (R * 0.92f, p0 + (p1 - p0) * (float) i / 40.0f);
                if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
            }
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (2.5f));
        };
        arc (posFromVu (-20.0f), posFromVu (0.0f), dim);
        arc (posFromVu (0.0f), 1.0f, red);

        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        for (float vu : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, 0.0f, 3.0f })
        {
            const float pos = posFromVu (vu);
            const auto a = pt (R * 0.92f, pos), b = pt (R * 0.84f, pos), l = pt (R * 0.74f, pos);
            g.setColour (vu > 0.0f ? red : dim);
            g.drawLine (b.x, b.y, a.x, a.y, 1.5f);
            g.drawText ((vu > 0 ? "+" : "") + juce::String ((int) vu),
                        juce::Rectangle<float> (26.0f, 12.0f).withCentre (l), juce::Justification::centred);
        }
        g.setColour (dim);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText ("VU", r.withTrimmedTop (r.getHeight() * 0.62f).withTrimmedBottom (4.0f), juce::Justification::centred);

        const auto tip = pt (R * 0.95f, disp);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawLine (cx + 1.5f, py, tip.x + 1.5f, tip.y + 1.5f, 3.0f);
        g.setColour (amber);
        g.drawLine (cx, py, tip.x, tip.y, 2.0f);
        g.restoreState();
    }

private:
    float disp = 0.0f, painted = 1000.0f;
};

// ---------------------------------------------------------------- LUFS-uitlezing
class LufsDisplay : public juce::Component
{
public:
    void setValues (float momentary, float shortTerm, float integrated)
    {
        if (momentary != v[0] || shortTerm != v[1] || integrated != v[2])
        {
            v[0] = momentary; v[1] = shortTerm; v[2] = integrated;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (track);
        g.fillRoundedRectangle (r, 6.0f);
        static const char* names[3] = { "MOMENTARY", "SHORT-TERM", "INTEGRATED" };
        const float cw = r.getWidth() / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            auto cell = juce::Rectangle<float> (r.getX() + (float) i * cw, r.getY(), cw, r.getHeight());
            g.setColour (dim);
            g.setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
            g.drawText (names[i], cell.removeFromTop (14.0f).withTrimmedTop (2.0f), juce::Justification::centred);
            g.setColour (i == 2 ? green : text);
            g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
            g.drawText (v[i] <= -100.0f ? juce::String ("--") : juce::String (v[i], 1), cell, juce::Justification::centred);
        }
    }

private:
    float v[3] = { -120.0f, -120.0f, -120.0f };
};
} // namespace bp::ui
