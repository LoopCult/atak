#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
const auto cBg       = juce::Colour (0xff111111);
const auto cHeader   = juce::Colour (0xff1a1a1a);
const auto cPanel    = juce::Colour (0xff1a1a1a);
const auto cEdge     = juce::Colour (0xff2c2c2c);
const auto cAccent   = juce::Colour (0xffffe066);
const auto cText     = juce::Colour (0xfff3f3ef);
const auto cDim      = juce::Colour (0xff8d8d87);
const auto cLineBtn  = juce::Colour (0xff4a4a4a);
const auto cRed      = juce::Colour (0xffe0475a);

const juce::Colour bandColour[4] = { juce::Colour (0xffe0475a), juce::Colour (0xffe8903a), juce::Colour (0xffe3c447), juce::Colour (0xff5ee0c1) };

constexpr int W = 860, H = 520;
constexpr int colW = 162, colGap = 8, colTop = 46, colH = 466, colX0 = 9;      // five equal columns: four bands and the master
constexpr int masterX = colX0 + 4 * (colW + colGap);

float interpolate (const float* xs, const float* ys, int n, float x)
{
    if (x <= xs[0]) return ys[0];
    for (int i = 1; i < n; ++i)
        if (x <= xs[i])
            return ys[i - 1] + (ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
    return ys[n - 1];
}

float toDb (float amp) { return 20.0f * std::log10 (juce::jmax (amp, 1.0e-6f)); }

// meter axis: 0 at the top (0 dBFS), 1 at the bottom
float meterFrac (float dB)
{
    static const float db[]   = { -80.0f, -48.0f, -36.0f, -24.0f, -12.0f, -6.0f, 0.0f };
    static const float frac[] = { 1.0f, 0.93f, 0.8f, 0.62f, 0.38f, 0.19f, 0.0f };
    return interpolate (db, frac, 7, dB);
}

juce::Typeface::Ptr typeface (bool bold)
{
    static const auto regular = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansRegular_ttf, (size_t) BinaryData::InstrumentSansRegular_ttfSize);
    static const auto heavy   = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansBold_ttf, (size_t) BinaryData::InstrumentSansBold_ttfSize);
    return bold ? heavy : regular;
}

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (typeface (bold)).withHeight (size));
}

juce::String fmtHz (double f)
{
    return f >= 10000.0 ? juce::String (f / 1000.0, 1) + "k" : juce::String (juce::roundToInt (f));
}
}

// ---------------------------------------------------------------------------

class AtakLook : public juce::LookAndFeel_V4
{
public:
    AtakLook() { setDefaultSansSerifTypeface (typeface (false)); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        const auto colour = s.findColour (juce::Slider::rotarySliderFillColourId);
        const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
        const bool showText = (bool) s.getProperties().getWithDefault ("text", false);
        const auto b = juce::Rectangle<int> (x, y, w, h).toFloat();
        const auto c = b.getCentre();
        const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;
        const float stroke = juce::jmax (3.0f, R * 0.09f);
        const float arcR = R - stroke * 0.5f;
        const float angle = startAngle + pos * (endAngle - startAngle);

        const float faceR = arcR - stroke * 1.5f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2c), c.x, c.y - faceR, juce::Colour (0xff19191a), c.x, c.y + faceR, false));
        g.fillEllipse (c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f);
        g.setColour (juce::Colour (0xff3a3a3c));
        g.drawEllipse (c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f, 1.0f);

        juce::Path track, value;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (0xff2e2e30));
        g.strokePath (track, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float mid = 0.5f * (startAngle + endAngle);
        const float a0 = bipolar ? juce::jmin (mid, angle) : startAngle, a1 = bipolar ? juce::jmax (mid, angle) : angle;
        if (a1 - a0 > 0.01f)
        {
            value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
            g.setColour (colour);
            g.strokePath (value, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (showText)
        {
            juce::String t = s.getTextFromValue (s.getValue()), sign;
            if (t.startsWithChar ('+') || t.startsWithChar ('-')) { sign = t.substring (0, 1); t = t.substring (1); }
            const auto f = font (R > 30.0f ? 17.0f : 13.0f);
            auto widthOf = [&f] (const juce::String& str)
            {
                juce::GlyphArrangement ga;
                ga.addLineOfText (f, str, 0.0f, 0.0f);
                return ga.getBoundingBox (0, -1, true).getWidth();
            };
            const float w = widthOf (t), ws = sign.isEmpty() ? 0.0f : widthOf (sign);
            g.setColour (cText);
            g.setFont (f);
            g.drawText (t, juce::Rectangle<float> (c.x - w * 0.5f - 2.0f, c.y - 12.0f, w + 4.0f, 24.0f), juce::Justification::centred);   // digits on the centre line
            if (sign.isNotEmpty())
                g.drawText (sign, juce::Rectangle<float> (c.x - w * 0.5f - ws - 3.0f, c.y - 12.0f, ws + 3.0f, 24.0f), juce::Justification::centredRight);
        }
        else if (R >= 20.0f)
        {
            const float dr = arcR - stroke * 1.9f, dotR = juce::jmax (2.5f, R * 0.04f);
            g.setColour (juce::Colours::white);
            g.fillEllipse (c.x + std::sin (angle) * dr - dotR, c.y - std::cos (angle) * dr - dotR, dotR * 2.0f, dotR * 2.0f);
        }
    }

    void drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging) override
    {
        g.setColour (cDim.withAlpha (over || dragging ? 1.0f : 0.7f));
        for (int i = 1; i <= 3; ++i)
        {
            const float o = (float) i * 3.0f;
            g.drawLine ((float) w - 1.0f, (float) h - o, (float) w - o, (float) h - 1.0f, 1.0f);
        }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        const auto box = r.reduced (0.5f);
        if (on) { g.setColour (cAccent); g.fillRoundedRectangle (box, 4.0f); }
        else    { g.setColour (over ? cDim : cLineBtn); g.drawRoundedRectangle (box, 4.0f, 1.0f); }
        g.setColour (on ? juce::Colours::black : cText);
        g.setFont (font (13.0f, true));
        g.drawText (b.getButtonText(), r.toNearestInt(), juce::Justification::centred);
    }
};

// ---------------------------------------------------------------------------

// One band's recent past: what came in (red) and what leaves (band colour), as a mirrored envelope.
class BandView : public juce::Component, private juce::Timer
{
public:
    BandView (AtakProcessor& p, int bandIndex) : proc (p), band (bandIndex) { startTimerHz (60); }

    void refresh()
    {
        const uint32_t w = proc.data.write.load (std::memory_order_acquire);
        for (int k = 0; k < atak::numHist; ++k)
        {
            const size_t idx = (size_t) ((w + (uint32_t) k) % (uint32_t) atak::numHist);
            pre[k]  = proc.data.hist[band][0][idx].load (std::memory_order_relaxed);
            post[k] = proc.data.hist[band][1][idx].load (std::memory_order_relaxed);
        }

        // the picture scrolls on a steady clock instead of jumping by whole columns each time the audio thread delivers a block:
        // `pos` runs at the column rate, held between 0 and 12 columns behind the data that has really arrived (about 70 ms at most)
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (! started) { started = true; lastTime = now; lastW = w; }
        const double dt = juce::jlimit (0.0, 0.1, now - lastTime);
        lastTime = now;
        lastW = w;
        double lag = (double) w - pos;
        if (lag > 12.0 || lag < 0.0) { pos = (double) w - juce::jlimit (0.0, 12.0, lag > 12.0 ? 4.0 : 0.0); lag = (double) w - pos; }
        const double rate = 1.0 + 0.03 * juce::jlimit (-1.0, 1.0, (lag - 4.0) / 4.0);        // drift back towards a lag of about 4 columns
        pos = juce::jmin ((double) w, pos + dt / colSeconds * rate);
        lagCols = (float) ((double) w - pos);

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const float cy = b.getCentreY(), half = b.getHeight() * 0.5f - 2.0f;
        const float dx = b.getWidth() / (float) (atak::numHist - 1);
        const float shift = -lagCols * dx;                       // newest column sits `lagCols` left of the edge (a few pixels of empty space at most)
        auto draw = [&] (const float* v, juce::Colour colour)
        {
            juce::Path p;
            auto yOf = [&] (int i) { return half * std::sqrt (juce::jmin (1.0f, v[i] / scaleMax)); };
            p.startNewSubPath (b.getX() + shift, cy - yOf (0));
            for (int i = 1; i < atak::numHist; ++i) p.lineTo (b.getX() + shift + dx * (float) i, cy - yOf (i));
            for (int i = atak::numHist - 1; i >= 0; --i) p.lineTo (b.getX() + shift + dx * (float) i, cy + yOf (i));
            p.closeSubPath();
            g.setColour (colour);
            g.fillPath (p);
        };
        draw (pre, cRed.withAlpha (0.55f));
        draw (post, bandColour[band]);
        g.setColour (juce::Colour (0xffd8e2ea).withAlpha (0.6f));
        g.fillRect (b.getX(), (float) (int) cy, b.getWidth(), 1.0f);
    }

private:
    void timerCallback() override { refresh(); }

    static constexpr double colSeconds = 0.006;
    AtakProcessor& proc;
    int band;
    float pre[atak::numHist] {}, post[atak::numHist] {};
    static constexpr float scaleMax = 1.0f;                  // fixed: full scale at the edge, so the height never moves by itself
    float lagCols = 0.0f;
    double pos = 0.0, lastTime = 0.0;
    uint32_t lastW = 0;
    bool started = false;
};

// The yellow tag on the border between two columns: drag up or down to move that crossover, double-click to type it.
class XoChip : public juce::Component
{
public:
    // eff: the value as it really works; lo / hi: how far the neighbouring crossovers let this one move (0 = no limit)
    XoChip (juce::RangedAudioParameter& p, std::function<float()> eff, std::function<float()> lo, std::function<float()> hi)
        : param (p), effective (std::move (eff)), lowLimit (std::move (lo)), highLimit (std::move (hi)),
          att (p, [this] (float) { repaint(); })
    {
        att.sendInitialUpdate();
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);

        edit.setJustification (juce::Justification::centred);
        edit.setFont (font (12.0f, true));
        edit.setColour (juce::TextEditor::backgroundColourId, cBg);
        edit.setColour (juce::TextEditor::textColourId, cAccent);
        edit.setColour (juce::TextEditor::outlineColourId, cAccent);
        edit.setColour (juce::TextEditor::focusedOutlineColourId, cAccent);
        edit.setColour (juce::CaretComponent::caretColourId, cAccent);
        edit.setColour (juce::TextEditor::highlightColourId, cAccent.withAlpha (0.3f));
        edit.setIndents (2, 4);
        edit.setInputRestrictions (8, "0123456789.,kKhHzZ ");
        edit.onReturnKey = [this] { commit(); };
        edit.onEscapeKey = [this] { stopEditing(); };
        edit.onFocusLost = [this] { if (editing) commit(); };
        edit.setVisible (false);
        addChildComponent (edit);
    }

    void resized() override { edit.setBounds (getLocalBounds()); }

    void mouseDown (const juce::MouseEvent&) override { if (editing) return; startValue = effective(); dragging = true; att.beginGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        // up raises the frequency, down lowers it (about an octave per 80 px)
        att.setValueAsPartOfGesture (limit (startValue * std::pow (2.0f, -(float) e.getDistanceFromDragStartY() / 80.0f)));
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) att.endGesture(); dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        editing = true;
        edit.setText (fmtHz (effective()), false);
        edit.setVisible (true);
        edit.grabKeyboardFocus();
        edit.selectAll();
        repaint();
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& d) override
    {
        if (d.deltaY != 0.0f) att.setValueAsCompleteGesture (limit (effective() * (d.deltaY > 0.0f ? 1.06f : 1.0f / 1.06f)));
    }

    void paint (juce::Graphics& g) override
    {
        if (editing) return;
        const auto r = getLocalBounds().toFloat();
        g.setColour (cBg);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (cAccent);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        g.setFont (font (12.0f, true));
        g.drawText (fmtHz (effective()), r.toNearestInt(), juce::Justification::centred);
    }

private:
    float limit (float v) const
    {
        const auto range = param.getNormalisableRange();
        float lo = range.start, hi = range.end;
        if (const float l = lowLimit()  ; l > 0.0f) lo = juce::jmax (lo, l);
        if (const float h = highLimit() ; h > 0.0f) hi = juce::jmin (hi, h);
        if (lo > hi) lo = hi = juce::jlimit (range.start, range.end, lo);
        return juce::jlimit (lo, hi, v);
    }

    // accepts "3500", "3.5k", "3500 Hz"
    void commit()
    {
        auto t = edit.getText().trim().toLowerCase().replace ("hz", "").replace (",", ".").trim();
        double v = t.getDoubleValue();
        if (t.endsWithChar ('k')) v = t.dropLastCharacters (1).getDoubleValue() * 1000.0;
        if (v > 0.0) att.setValueAsCompleteGesture (limit ((float) v));
        stopEditing();
    }
    void stopEditing()
    {
        editing = false;
        edit.setVisible (false);
        repaint();
    }

    juce::RangedAudioParameter& param;
    std::function<float()> effective, lowLimit, highLimit;
    float startValue = 0.0f;
    bool editing = false, dragging = false;
    juce::TextEditor edit;
    juce::ParameterAttachment att;
};

// Peak meters in and out of the plugin, side by side, with a shared scale between them.
class MeterView : public juce::Component, private juce::Timer
{
public:
    explicit MeterView (AtakProcessor& p) : proc (p) { startTimerHz (30); }

    static constexpr int barTop = 16, barH = 166, barW = 12;
    juce::Rectangle<float> bar (int i) const
    {
        const float w = (float) getWidth();
        const float xs[4] = { 22.0f, 38.0f, w - 22.0f - 28.0f, w - 22.0f - 12.0f };
        return { xs[i], (float) barTop, (float) barW, (float) barH };
    }

    void tick()
    {
        constexpr float dt = 1.0f / 30.0f;
        for (int i = 0; i < 4; ++i)
        {
            const float v = toDb (proc.takeMeter (i));
            level[i] = v > level[i] ? v : juce::jmax (v, level[i] - 30.0f * dt);
            if (v >= hold[i]) { hold[i] = v; holdTime[i] = 1.2f; }
            else if ((holdTime[i] -= dt) <= 0.0f) hold[i] = juce::jmax (level[i], hold[i] - 20.0f * dt);
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth();
        g.setColour (cText);
        g.setFont (font (13.0f, true));
        g.drawText ("IN", (int) bar (0).getX() - 4, 0, 36, 16, juce::Justification::centred);
        g.drawText ("OUT", (int) bar (2).getX() - 4, 0, 36, 16, juce::Justification::centred);
        g.setColour (cDim);
        g.setFont (font (11.0f));
        for (int m : { 0, -6, -12, -24, -48 })
            g.drawText (juce::String (m), (int) (w * 0.5f) - 18, barTop + (int) ((float) barH * meterFrac ((float) m)) - 7, 36, 14, juce::Justification::centred);

        for (int i = 0; i < 4; ++i)
        {
            const auto r = bar (i);
            g.setColour (juce::Colour (0xff0e0e0f));
            g.fillRect (r);
            const float y = r.getY() + r.getHeight() * meterFrac (level[i]);
            g.setColour (level[i] > 0.0f ? cRed : juce::Colour (0xffc8c8ca));
            g.fillRect (r.withTop (y));
            const float hy = r.getY() + r.getHeight() * meterFrac (hold[i]);
            g.setColour (juce::Colour (0xffe8e8ea));
            g.fillRect (r.getX(), hy - 1.0f, r.getWidth(), 2.0f);
        }
    }

private:
    void timerCallback() override { tick(); }

    AtakProcessor& proc;
    float level[4] { -100.0f, -100.0f, -100.0f, -100.0f }, hold[4] { -100.0f, -100.0f, -100.0f, -100.0f }, holdTime[4] {};
};

class SegmentedChoice : public juce::Component
{
public:
    SegmentedChoice (juce::RangedAudioParameter& p, juce::StringArray labelsIn)
        : labels (std::move (labelsIn)), att (p, [this] (float v) { index = juce::roundToInt (v); repaint(); })
    {
        att.sendInitialUpdate();
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = juce::jlimit (0, labels.size() - 1, (int) ((float) e.x / (float) juce::jmax (1, getWidth()) * (float) labels.size()));
        att.setValueAsCompleteGesture ((float) i);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float gap = 6.0f;
        const float w = (r.getWidth() - gap * (float) (labels.size() - 1)) / (float) labels.size();
        for (int i = 0; i < labels.size(); ++i)
        {
            const auto seg = juce::Rectangle<float> (r.getX() + (w + gap) * (float) i, r.getY(), w, r.getHeight());
            if (i == index) { g.setColour (cAccent); g.fillRoundedRectangle (seg, 4.0f); }
            else            { g.setColour (cLineBtn); g.drawRoundedRectangle (seg, 4.0f, 1.0f); }
            g.setColour (i == index ? juce::Colours::black : cText);
            g.setFont (font (13.0f, true));
            g.drawText (labels[i], seg.toNearestInt(), juce::Justification::centred);
        }
    }

private:
    juce::StringArray labels;
    int index = 0;
    juce::ParameterAttachment att;
};

// Double-click the number next to a small knob (the knob itself resets on double-click) and type an exact value ("-3.1", "-3,1 dB", "50 %"): Return sets it, Esc cancels.
class ValueEdit : public juce::Component
{
public:
    explicit ValueEdit (juce::Slider& s) : slider (s)
    {
        edit.setJustification (juce::Justification::centred);
        edit.setFont (font (13.0f, true));
        edit.setColour (juce::TextEditor::backgroundColourId, cBg);
        edit.setColour (juce::TextEditor::textColourId, cAccent);
        edit.setColour (juce::TextEditor::outlineColourId, cAccent);
        edit.setColour (juce::TextEditor::focusedOutlineColourId, cAccent);
        edit.setColour (juce::CaretComponent::caretColourId, cAccent);
        edit.setColour (juce::TextEditor::highlightColourId, cAccent.withAlpha (0.3f));
        edit.setIndents (2, 1);
        edit.setInputRestrictions (10, "0123456789.,-+dBb% ");
        edit.onReturnKey = [this] { commit(); };
        edit.onEscapeKey = [this] { stop(); };
        edit.onFocusLost = [this] { if (editing) commit(); };
        edit.setVisible (false);
        addChildComponent (edit);
    }
    void resized() override { edit.setBounds (getLocalBounds()); }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        editing = true;
        edit.setText (juce::String (slider.getValue(), 1), false);
        edit.setVisible (true);
        edit.grabKeyboardFocus();
        edit.selectAll();
    }

private:
    void commit()
    {
        auto t = edit.getText().trim().replace (",", ".").replace ("dB", "").replace ("db", "").replace ("%", "").trim();
        if (t.containsAnyOf ("0123456789"))
            slider.setValue (juce::jlimit (slider.getMinimum(), slider.getMaximum(), t.getDoubleValue()), juce::sendNotificationSync);
        stop();
    }
    void stop()
    {
        editing = false;
        edit.setVisible (false);
        if (auto* p = getParentComponent()) p->repaint();
    }

    juce::Slider& slider;
    juce::TextEditor edit;
    bool editing = false;
};

class LogoLink : public juce::Component
{
public:
    LogoLink() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && contains (e.getPosition()))
            juce::URL ("https://loopcult.com").launchInDefaultBrowser();
    }
};

// ---------------------------------------------------------------------------

AtakEditor::AtakEditor (AtakProcessor& p)
    : AudioProcessorEditor (&p), proc (p), look (std::make_unique<AtakLook>())
{
    setLookAndFeel (look.get());
    logo = juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
    auto& st = proc.apvts;

    auto setupKnob = [this] (juce::Slider& s, juce::Colour colour, bool bipolar, bool text)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s.setColour (juce::Slider::rotarySliderFillColourId, colour);
        s.getProperties().set ("bipolar", bipolar);
        s.getProperties().set ("text", text);
        s.onValueChange = [this] { repaint(); };
        addAndMakeVisible (s);
    };
    auto signed1 = [] (const char* suffix) { return [suffix] (double v) { return juce::String::formatted ("%+.1f", v) + suffix; }; };

    for (int b = 0; b < nb; ++b)
    {
        const juce::String id = AtakProcessor::bandId (b);
        view[b] = std::make_unique<BandView> (proc, b);
        addAndMakeVisible (*view[b]);

        setupKnob (tKnob[b], bandColour[b], true, true);
        tAtt[b] = std::make_unique<SliderAtt> (st, "t_" + id, tKnob[b]);
        tKnob[b].textFromValueFunction = signed1 ("");
        setupKnob (mkKnob[b], bandColour[b], true, false);
        mkAtt[b] = std::make_unique<SliderAtt> (st, "mk_" + id, mkKnob[b]);
        mkKnob[b].textFromValueFunction = signed1 (" dB");
        mkEdit[b] = std::make_unique<ValueEdit> (mkKnob[b]);
        addAndMakeVisible (*mkEdit[b]);

        muteBtn[b].setButtonText ("M"); soloBtn[b].setButtonText ("S"); bypBtn[b].setButtonText ("B");
        for (auto* btn : { &muteBtn[b], &soloBtn[b], &bypBtn[b] })
        {
            btn->setMouseCursor (juce::MouseCursor::PointingHandCursor);
            addAndMakeVisible (*btn);
        }
        autoBtn[b].setButtonText ("Auto");
        autoBtn[b].setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible (autoBtn[b]);
        autoAtt[b] = std::make_unique<ButtonAtt> (st, "ag_" + id, autoBtn[b]);
        muteAtt[b] = std::make_unique<ButtonAtt> (st, "mu_" + id, muteBtn[b]);
        soloAtt[b] = std::make_unique<ButtonAtt> (st, "so_" + id, soloBtn[b]);
        bypAtt[b]  = std::make_unique<ButtonAtt> (st, "by_" + id, bypBtn[b]);
    }
    static const char* xoIds[3] = { "xo1", "xo2", "xo3" };
    for (int i = 0; i < 3; ++i)
    {
        chip[i] = std::make_unique<XoChip> (*st.getParameter (xoIds[i]),
            [this, i] { double f[3]; proc.effectiveCrossovers (f); return (float) f[i]; },
            [this, i] { double f[3]; proc.effectiveCrossovers (f); return i > 0 ? (float) (f[i - 1] * AtakProcessor::xoGap) : 0.0f; },
            [this, i] { double f[3]; proc.effectiveCrossovers (f); return i < 2 ? (float) (f[i + 1] / AtakProcessor::xoGap) : 0.0f; });
        addAndMakeVisible (*chip[i]);
        xoAtt[i] = std::make_unique<juce::ParameterAttachment> (*st.getParameter (xoIds[i]), [this] (float) { repaint(); });
    }

    setupKnob (masterKnob, juce::Colour (0xfff3f3ef), true, true);
    masterAtt = std::make_unique<SliderAtt> (st, "t_master", masterKnob);
    masterKnob.textFromValueFunction = signed1 ("");
    meters = std::make_unique<MeterView> (proc);
    addAndMakeVisible (*meters);

    setupKnob (mixKnob, juce::Colour (0xffe3c447), false, false);
    mixAtt = std::make_unique<SliderAtt> (st, "mix", mixKnob);
    setupKnob (outKnob, juce::Colour (0xff5b84e8), true, false);
    outAtt = std::make_unique<SliderAtt> (st, "out", outKnob);
    outKnob.textFromValueFunction = signed1 (" dB");
    mixEdit = std::make_unique<ValueEdit> (mixKnob);
    outEdit = std::make_unique<ValueEdit> (outKnob);
    for (auto* e : { mixEdit.get(), outEdit.get() }) addAndMakeVisible (*e);

    slopeSel = std::make_unique<SegmentedChoice> (*st.getParameter ("slope"), juce::StringArray { "24", "12", "6" });
    addAndMakeVisible (*slopeSel);
    logoLink = std::make_unique<LogoLink>();
    addAndMakeVisible (*logoLink);

    deltaBtn.setButtonText ("Delta");
    bypassBtn.setButtonText ("Bypass");
    for (auto* btn : { &deltaBtn, &bypassBtn })
    {
        btn->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible (*btn);
    }
    initBtn.setButtonText ("Init");
    initBtn.setClickingTogglesState (false);                    // a plain push button, no state
    initBtn.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    initBtn.onClick = [this] { proc.resetAllToDefaults(); };
    addAndMakeVisible (initBtn);
    clipBtn.setButtonText ("Clip");
    clipBtn.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible (clipBtn);
    clipAtt = std::make_unique<ButtonAtt> (st, "clip", clipBtn);
    deltaAtt = std::make_unique<ButtonAtt> (st, "delta", deltaBtn);
    bypassAtt = std::make_unique<ButtonAtt> (st, "bypass", bypassBtn);

    const int startW = juce::jlimit (430, 1720, proc.editorWidth.load());
    setResizable (true, false);
    corner = std::make_unique<juce::ResizableCornerComponent> (this, getConstrainer());
    addAndMakeVisible (*corner);
    setResizeLimits (430, 260, 1720, 1040);
    getConstrainer()->setFixedAspectRatio ((double) W / (double) H);
    setSize (startW, juce::roundToInt ((float) startW * (float) H / (float) W));
}

AtakEditor::~AtakEditor()
{
    setLookAndFeel (nullptr);
}

void AtakEditor::refreshForTest()
{
    for (auto& v : view) v->refresh();
    meters->tick();
}

void AtakEditor::resized()
{
    if (corner != nullptr)
        corner->setBounds (getWidth() - 12, getHeight() - 12, 12, 12);

    for (int b = 0; b < nb; ++b)
    {
        const int x = colX0 + b * (colW + colGap), cx = x + colW / 2, y = colTop;
        view[b]->setBounds (x + 10, y + 46, colW - 20, 166);
        tKnob[b].setBounds (cx - 46, y + 288 - 46, 92, 92);
        mkKnob[b].setBounds (x + 30 - 17, y + 382 - 17, 34, 34);
        mkEdit[b]->setBounds (x + 50, y + 372, 56, 20);
        autoBtn[b].setBounds (x + colW - 14 - 44, y + 371, 44, 22);
        const int bw = (colW - 28 - 12) / 3;
        muteBtn[b].setBounds (x + 14, y + 420, bw, 30);
        soloBtn[b].setBounds (x + 14 + bw + 6, y + 420, bw, 30);
        bypBtn[b].setBounds (x + 14 + 2 * (bw + 6), y + 420, bw, 30);
    }
    for (int i = 0; i < 3; ++i)
        chip[i]->setBounds (colX0 + (i + 1) * (colW + colGap) - colGap / 2 - 23, colTop + 8, 46, 22);

    // the master column
    const int mcx = masterX + colW / 2, my = colTop;
    meters->setBounds (masterX, my + 40, colW, 190);
    masterKnob.setBounds (mcx - 46, my + 288 - 46, 92, 92);
    mixEdit->setBounds (masterX + 42 - 40, my + 388, 80, 16);
    outEdit->setBounds (masterX + colW - 42 - 40, my + 388, 80, 16);
    mixKnob.setBounds (masterX + 42 - 15, my + 370 - 15, 30, 30);
    outKnob.setBounds (masterX + colW - 42 - 15, my + 370 - 15, 30, 30);
    slopeSel->setBounds (masterX + 14, my + 406, colW - 28, 24);
    clipBtn.setBounds (masterX + 14, my + 436, colW - 28, 24);
    initBtn.setBounds (masterX - 6 - (colW - 6) / 2, 8, (colW - 6) / 2, 22);     // header, just left of Delta
    deltaBtn.setBounds (masterX, 8, (colW - 6) / 2, 22);                                     // header, right end
    bypassBtn.setBounds (masterX + (colW - 6) / 2 + 6, 8, (colW - 6) / 2, 22);
    logoLink->setBounds (8, 3, 38, 32);

    if (getWidth() > 0)
        proc.editorWidth = getWidth();
    const auto scaleT = juce::AffineTransform::scale ((float) getWidth() / (float) W);
    std::vector<juce::Component*> kids { mixEdit.get(), outEdit.get(), &mixKnob, &outKnob, &masterKnob, &deltaBtn, &bypassBtn, &clipBtn, &initBtn, slopeSel.get(), logoLink.get(), meters.get() };
    for (int b = 0; b < nb; ++b)
        for (auto* c : std::vector<juce::Component*> { mkEdit[b].get(), view[b].get(), &tKnob[b], &mkKnob[b], &muteBtn[b], &soloBtn[b], &bypBtn[b], &autoBtn[b] }) kids.push_back (c);
    for (auto& c : chip) kids.push_back (c.get());
    for (auto* c : kids) c->setTransform (scaleT);
}

void AtakEditor::paint (juce::Graphics& g)
{
    g.fillAll (cBg);
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / (float) W));

    g.setColour (cHeader);
    g.fillRect (0, 0, W, 38);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRect (0, 38, W, 2);
    if (logo.isValid())
    {
        g.setColour (juce::Colours::white);
        g.drawImage (logo, juce::Rectangle<float> (12.0f, 9.0f, 28.0f, 20.0f), juce::RectanglePlacement::centred, true);
    }
    g.setColour (cText);
    g.setFont (font (19.0f, true));
    g.drawText ("Atak", 48, 0, 200, 38, juce::Justification::centredLeft);

    // the version, quiet next to the name, so people can tell which one is installed (it comes from project(... VERSION ...) in CMake)
    juce::GlyphArrangement ga;
    ga.addLineOfText (font (19.0f, true), "Atak", 0.0f, 0.0f);
    g.setColour (cDim);
    g.setFont (font (11.0f));
    g.drawText ("v" ATAK_VERSION, 48 + juce::roundToInt (ga.getBoundingBox (0, -1, true).getWidth()) + 8, 3, 80, 38, juce::Justification::centredLeft);

    double fx[3];
    proc.effectiveCrossovers (fx);
    const double f1 = fx[0], f2 = fx[1], f3 = fx[2];
    const juce::String dash = juce::String (juce::CharPointer_UTF8 (" \xe2\x80\x93 "));
    const juce::String ranges[nb] = { "20" + dash + fmtHz (f1), fmtHz (f1) + dash + fmtHz (f2),
                                      fmtHz (f2) + dash + fmtHz (f3), fmtHz (f3) + dash + "20k" };

    for (int col = 0; col < nb + 1; ++col)
    {
        const bool master = col == nb;
        const int x = colX0 + col * (colW + colGap), cx = x + colW / 2, y = colTop;
        g.setColour (master ? juce::Colour (0xff161616) : cPanel);
        g.fillRoundedRectangle ((float) x, (float) y, (float) colW, (float) colH, 4.0f);
        g.setColour (master ? cAccent.withAlpha (0.5f) : cEdge);
        g.drawRoundedRectangle ((float) x + 0.5f, (float) y + 0.5f, (float) colW - 1.0f, (float) colH - 1.0f, 4.0f, 1.0f);

        if (master)
        {
            g.setColour (cText);
            g.setFont (font (20.0f));
            g.drawText ("master", x, y + 8, colW, 26, juce::Justification::centred);
        }
        else
        {
            g.setColour (cDim);                                       // quiet and small: the crossover tags are the thing to grab
            g.setFont (font (13.0f));
            g.drawText (ranges[col] + " Hz", x, y + 10, colW, 18, juce::Justification::centred);
        }
        g.setColour (cDim);
        g.setFont (font (11.0f));
        g.drawText ("Transient", x, y + 228, colW, 14, juce::Justification::centred);

        if (! master)
        {
            g.drawText ("Makeup", x, y + 346, colW, 14, juce::Justification::centred);
            g.setColour (cText);
            g.setFont (font (13.0f));
            g.drawText (mkKnob[col].getTextFromValue (mkKnob[col].getValue()), x + 50, y + 372, 56, 20, juce::Justification::centredLeft);
        }
        else
        {
            g.drawText ("Dry / Wet", x + 42 - 40, y + 338, 80, 14, juce::Justification::centred);
            g.drawText ("Output", x + colW - 42 - 40, y + 338, 80, 14, juce::Justification::centred);
            g.setColour (cText);
            g.setFont (font (12.0f));
            g.drawText (juce::String (juce::roundToInt (mixKnob.getValue())) + " %", x + 42 - 40, y + 388, 80, 16, juce::Justification::centred);
            g.drawText (outKnob.getTextFromValue (outKnob.getValue()), x + colW - 42 - 40, y + 388, 80, 16, juce::Justification::centred);
        }
    }
}
