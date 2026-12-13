#pragma once
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Gui.h"

// Realtime spectrum van de uitgang, log-frequentie, met gekleurde banden en crossover-lijnen.
class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (BroadcastProcessor& p) : proc (p)
    {
        for (int i = 0; i < N; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (N - 1));
        mag.fill (-120.0f);
    }

    void update()
    {
        proc.copyLatestOutput (timeBuf.data(), N);
        for (int i = 0; i < N; ++i) fftBuf[(size_t) i] = timeBuf[(size_t) i] * window[(size_t) i];
        std::fill (fftBuf.begin() + N, fftBuf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);

        for (int k = 0; k < N / 2; ++k)
        {
            const float db = juce::Decibels::gainToDecibels (fftBuf[(size_t) k] / ((float) N * 0.25f), -120.0f);
            mag[(size_t) k] += (db > mag[(size_t) k] ? 0.6f : 0.12f) * (db - mag[(size_t) k]);
        }
        repaint();
    }

    // crossover-lijnen met de muis verslepen
    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (nearestCrossover (e.position.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor
                                                             : juce::MouseCursor::NormalCursor);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragIdx = nearestCrossover (e.position.x);
        if (dragIdx >= 0) if (auto* p = proc.apvts.getParameter (bp::xoId (dragIdx))) p->beginChangeGesture();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragIdx < 0) return;
        const float x = juce::jlimit (0.0f, (float) getWidth(), e.position.x);
        const float f = 20.0f * std::pow (1000.0f, x / (float) getWidth());
        if (auto* p = proc.apvts.getParameter (bp::xoId (dragIdx))) p->setValueNotifyingHost (p->convertTo0to1 (f));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragIdx >= 0) if (auto* p = proc.apvts.getParameter (bp::xoId (dragIdx))) p->endChangeGesture();
        dragIdx = -1;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const float w = r.getWidth(), h = r.getHeight();
        const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
        constexpr float fMin = 20.0f, fMax = 20000.0f, dbTop = 0.0f, dbBot = -90.0f;

        auto fx = [&] (float f) { return r.getX() + w * std::log (f / fMin) / std::log (fMax / fMin); };
        auto dy = [&] (float db) { return r.getBottom() - h * juce::jlimit (0.0f, 1.0f, (db - dbBot) / (dbTop - dbBot)); };

        // grid
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        for (float db : { -20.0f, -40.0f, -60.0f, -80.0f })
        {
            g.setColour (bp::ui::panelEdge.withAlpha (0.6f));
            g.drawHorizontalLine ((int) dy (db), r.getX(), r.getRight());
            g.setColour (bp::ui::dim.withAlpha (0.7f));
            g.drawText (juce::String ((int) db), (int) r.getX() + 3, (int) dy (db) - 12, 30, 12, juce::Justification::left);
        }
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            g.setColour (bp::ui::panelEdge.withAlpha (0.6f));
            g.drawVerticalLine ((int) fx (f), r.getY(), r.getBottom());
            g.setColour (bp::ui::dim.withAlpha (0.7f));
            g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f),
                        (int) fx (f) + 2, (int) r.getBottom() - 13, 30, 12, juce::Justification::left);
        }

        // crossovers
        float xo[bp::numSplits];
        for (int i = 0; i < bp::numSplits; ++i) xo[i] = proc.apvts.getRawParameterValue (bp::xoId (i))->load();
        float edges[bp::numBands + 1];
        edges[0] = fMin; edges[bp::numBands] = fMax;
        for (int i = 0; i < bp::numSplits; ++i) edges[i + 1] = xo[i];

        // spectrumpad
        juce::Path line;
        const int step = 2;
        for (int px = 0; px <= (int) w; px += step)
        {
            const float f0 = fMin * std::pow (fMax / fMin, (float) px / w);
            const float f1 = fMin * std::pow (fMax / fMin, (float) (px + step) / w);
            const float lo = juce::jlimit (0.0f, (float) (N / 2 - 2), f0 * (float) N / (float) sr);
            const float hi = juce::jlimit (0.0f, (float) (N / 2 - 2), f1 * (float) N / (float) sr);
            float v;
            if (hi - lo < 1.0f)
            {
                const float b = 0.5f * (lo + hi);
                const int i0 = (int) b;
                const float fr = b - (float) i0;
                v = mag[(size_t) i0] * (1.0f - fr) + mag[(size_t) i0 + 1] * fr;
            }
            else
            {
                v = -200.0f;
                for (int i = (int) lo; i <= (int) hi; ++i) v = juce::jmax (v, mag[(size_t) i]);
            }
            const float x = r.getX() + (float) px, y = dy (v);
            if (px == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        juce::Path fill (line);
        fill.lineTo (r.getRight(), r.getBottom());
        fill.lineTo (r.getX(), r.getBottom());
        fill.closeSubPath();

        for (int b = 0; b < bp::numBands; ++b)
        {
            const float x0 = fx (edges[b]), x1 = fx (edges[b + 1]);
            const auto c = bp::ui::bandColour (b);
            g.saveState();
            g.reduceClipRegion (juce::Rectangle<float> (x0, r.getY(), x1 - x0, h).toNearestInt());
            g.setColour (c.withAlpha (0.07f));
            g.fillRect (x0, r.getY(), x1 - x0, h);
            g.setGradientFill (juce::ColourGradient (c.withAlpha (0.55f), 0.0f, r.getY(), c.withAlpha (0.03f), 0.0f, r.getBottom(), false));
            g.fillPath (fill);
            g.setColour (c);
            g.strokePath (line, juce::PathStrokeType (1.6f));
            g.restoreState();
        }

        for (int i = 0; i < bp::numSplits; ++i)
        {
            const float x = fx (xo[i]);
            g.setColour (juce::Colours::white.withAlpha (i == dragIdx ? 0.9f : 0.35f));
            g.fillRect (x - (i == dragIdx ? 1.0f : 0.5f), r.getY(), i == dragIdx ? 2.0f : 1.0f, r.getHeight());
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.drawText (xo[i] >= 1000.0f ? juce::String (xo[i] / 1000.0f, 1) + "k" : juce::String ((int) xo[i]),
                        (int) x - 22, (int) r.getY() + 2, 44, 12, juce::Justification::centred);
        }
    }

private:
    int nearestCrossover (float px) const
    {
        int best = -1; float bestD = 8.0f;
        for (int i = 0; i < bp::numSplits; ++i)
        {
            const float f = proc.apvts.getRawParameterValue (bp::xoId (i))->load();
            const float x = (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f);
            if (std::abs (x - px) < bestD) { bestD = std::abs (x - px); best = i; }
        }
        return best;
    }

    int dragIdx = -1;
    static constexpr int order = 11, N = 1 << order;
    BroadcastProcessor& proc;
    juce::dsp::FFT fft { order };
    std::array<float, N> window {}, timeBuf {};
    std::array<float, 2 * N> fftBuf {};
    std::array<float, N / 2> mag {};
};
