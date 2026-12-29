// The story: its page in the menu, the words of a scene, and the task of a mission over the driving picture
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/UIManager.h"

namespace gcs {
using namespace look;

void UIManager::storyPage(UiContext& c, float x, float y, float w, float bottom) {
    const StoryProgress& p = *c.progressOfStory;
    const auto& all = storyMissions();
    const auto& chapters = storyChapters();
    auto play = [&](int k) { place = k, send(Event::StoryPlay); };
    if (m_page == Page::StoryFailed) {
        title(tr("Απέτυχες", "Mission failed"));
        m_menu.area(x, y, w, bottom);
        if (c.story.mission >= 0) m_menu.heading(tr(all[size_t(c.story.mission)].greek, all[size_t(c.story.mission)].english));
        if (!storyWhy.empty()) m_menu.note(storyWhy + ".");
        if (m_menu.button(tr("Ξανά", "Try again"), " ")) send(Event::StoryAgain);
        if (p.fails >= 2) m_menu.note(tr("Κάθε φορά γίνεται λίγο πιο εύκολο. Βοηθάει και ένα πιο γρήγορο αμάξι ή μετατροπές.", "Every time it becomes a little easier. A faster car or tuning helps too."));
        if (m_menu.button(tr("Άφησέ το για μετά", "Leave it for later"), " ")) send(Event::StoryLeave);
        return;
    }
    if (m_page == Page::StoryDone) {
        title(p.told() ? tr("Νύχτες Ασφάλτου", "Nights of Asphalt") : tr("Τα κατάφερες", "Mission complete"));
        m_menu.area(x, y, w, bottom);
        if (storyMoney > 0) m_menu.line(tr("Χρήματα", "Money"), "+" + euro(storyMoney), kGreen);
        if (storyXp > 0) m_menu.line(tr("Εμπειρία", "Experience"), format("+%.0f xp", storyXp), kGreen);
        if (!storyCar.empty()) m_menu.line(tr("Είναι δική σου", "It is yours"), storyCar, kGreen);
        m_menu.gap(10);
        if (!p.told()) {
            const StoryMission& n = all[size_t(p.next())];
            m_menu.heading(tr("ΕΠΟΜΕΝΟ", "NEXT"));
            if (m_menu.button(tr(n.greek, n.english), tr("συνέχισε την ιστορία", "go on with the story"))) play(p.next());
        } else {
            m_menu.note(tr("Τέλος της ιστορίας. Η Ελλάδα είναι ακόμα εκεί έξω, και μπορείς να ξαναπαίξεις κάθε αποστολή από τη σελίδα «Ιστορία».", "The end of the story. Greece is still out there, and you can play every mission again from the page “Story”."));
        }
        if (m_menu.button(tr("Οδήγησε ελεύθερα", "Drive freely"), " ")) send(Event::Resume);
        return;
    }
    title(tr("Νύχτες Ασφάλτου", "Nights of Asphalt"));
    m_menu.area(x, y, w, bottom);
    const bool busy = c.missions.active() || c.story.playing;
    if (busy) m_menu.note(tr("Τελείωσε ή ακύρωσε πρώτα αυτό που κάνεις.", "Finish or cancel what you are doing first."));
    if (c.online.on()) {
        m_menu.note(tr("Η ιστορία παίζεται μόνο χωρίς σύνδεση.", "The story can only be played offline."));
        return;
    }
    m_menu.progress(p.told() ? tr("Η ιστορία ειπώθηκε", "The story is told") : tr("Η ιστορία σου", "Your story"), format("%d / %zu", p.next(), all.size()), float(p.next()) / float(all.size()));
    if (!p.told()) {
        const StoryMission& n = all[size_t(p.next())];
        if (m_menu.button(p.next() ? tr("Συνέχισε: ", "Continue: ") + tr(n.greek, n.english) : tr("Ξεκίνα την ιστορία", "Begin the story"), tr(n.goal, n.goalEnglish)) && !busy) play(p.next());
        if (!p.next()) m_menu.note(tr("Τρία χρόνια μετά το ατύχημα του αδερφού σου γυρίζεις στην Αθήνα, να μάθεις ποιος έκοψε τα φρένα του. 6 κεφάλαια, από τη Συγγρού έως τη Θεσσαλονίκη και τη Μύκονο.",
                                      "Three years after your brother's crash you return to Athens to find out who cut his brakes. 6 chapters, from Syngrou to Thessaloniki and Mykonos."));
    }
    for (size_t k = 0; k < chapters.size(); k++) {
        const int from = chapters[k].first, to = k + 1 < chapters.size() ? chapters[k + 1].first : int(all.size());
        if (from > p.next()) {
            m_menu.heading(std::to_string(k + 1) + ".  " + tr("Κλειδωμένο", "Locked"));
            continue;
        }
        m_menu.heading(std::to_string(k + 1) + ".  " + tr(chapters[k].greek, chapters[k].english));
        for (int i = from; i < to && i < p.next(); i++)
            if (m_menu.button("✓  " + std::string(tr(all[size_t(i)].greek, all[size_t(i)].english)), tr("ξανά", "again")) && !busy) play(i);
    }
    m_menu.note(tr("Όλα τα πρόσωπα είναι φανταστικά. Στον αληθινό δρόμο οδήγα ήρεμα.", "All people are invented. On the real road, drive calmly."));
}

// Bars above and below, the words, the choice
void UIManager::storyScene(UiContext& c) {
    const StoryView& v = c.story;
    const float s = m_s, bar = 128 * s * v.open;
    const Colour black{0, 0, 0, 1};
    m_draw.fill(0, 0, m_w, bar, black, black, black, black);
    m_draw.fill(0, m_h - bar, m_w, bar, black, black, black, black);
    storyPick = -1;
    if (v.cardAge < 5.5f && !v.card.empty()) { // chapter and title
        const float a = saturate((v.cardAge - 0.5f) * 1.5f) * saturate((5.5f - v.cardAge) * 1.5f), x = 110 * s, y = 180 * s;
        m_draw.shadow(x - 20 * s, y - 10 * s, m_draw.width(Font::Title, 84 * s, v.card) + 60 * s, 130 * s, Colour{0, 0, 0, 0.42f * a}, 30 * s, 60 * s);
        m_draw.text(Font::Strong, 21 * s, x, y, v.cardText, kAccent.fade(a), Align::Left, 2 * s);
        m_draw.text(Font::Title, 84 * s, x, y + 40 * s, v.card, kWhite.fade(a));
        m_draw.box(x, y + 116 * s, 120 * s * saturate((v.cardAge - 0.5f) * 0.8f), 4 * s, kAccent.fade(a), 2 * s);
    }
    const auto& in = c.input;
    const std::string use = in.device() == InputDevice::Gamepad ? "A" : "Enter", skip = in.device() == InputDevice::Gamepad ? "B" : "Esc";
    if (v.choosing) {
        const float w = 1000 * s, x = m_w / 2 - w / 2, y = m_h * 0.52f;
        m_draw.shadow(x, y - 70 * s, w, 250 * s, Colour{0, 0, 0, 0.55f}, 20 * s, 50 * s);
        m_draw.text(Font::Head, 44 * s, m_w / 2, y - 60 * s, v.question, kWhite, Align::Centre);
        for (int i = 0; i < 2; i++) {
            const float by = y + float(i) * 82 * s + 10 * s;
            const auto& m = in.mouse;
            const bool over = m.x >= x && m.x < x + w && m.y >= by && m.y < by + 70 * s, on = i == v.chosen;
            if (over) storyPick = i;
            m_draw.box(x, by, w, 70 * s, on ? kAccent.fade(0.94f) : Colour::hex(0x0A0E14, over ? 0.95f : 0.82f), 12 * s);
            m_draw.text(Font::Strong, 27 * s, m_w / 2, by + 25 * s, v.option[i], kWhite, Align::Centre);
        }
        return;
    }
    if (!v.text.empty()) {
        const float a = saturate(v.age * 5), wide = std::min(1240 * s, m_w - 160 * s), size = (v.speaker.empty() ? 29 : 32) * s;
        const Font font = v.speaker.empty() ? Font::Text : Font::Strong;
        // lines, each in the middle
        std::vector<std::string> rows(1);
        std::string word;
        for (size_t i = 0; i <= v.text.size(); i++) {
            if (i < v.text.size() && v.text[i] != ' ') {
                word += v.text[i];
                continue;
            }
            if (!rows.back().empty() && m_draw.width(font, size, rows.back() + " " + word) > wide) rows.push_back(word);
            else rows.back() += (rows.back().empty() ? "" : " ") + word;
            word.clear();
        }
        const float high = float(rows.size()) * 42 * s + (v.speaker.empty() ? 0 : 34 * s);
        float y = m_h - bar - high - 26 * s;
        float w = 0;
        for (const std::string& r : rows) w = std::max(w, m_draw.width(font, size, r));
        m_draw.shadow(m_w / 2 - w / 2 - 30 * s, y - 8 * s, w + 60 * s, high + 12 * s, Colour{0, 0, 0, 0.52f * a}, 24 * s, 44 * s);
        if (!v.speaker.empty()) m_draw.text(Font::Strong, 21 * s, m_w / 2, y, v.speaker, Colour::hex(v.colour).fade(a), Align::Centre, 1.5f * s), y += 34 * s;
        for (const std::string& r : rows) m_draw.text(font, size, m_w / 2, y, r, (v.speaker.empty() ? Colour::hex(0xDCE4EC) : kWhite).fade(a), Align::Centre), y += 42 * s;
    }
    m_draw.text(Font::Text, 18 * s, m_w - 60 * s, m_h - 52 * s, use + tr("  συνέχεια      ", "  next      ") + skip + tr("  πέρασέ το", "  skip"), kFaint.fade(v.open), Align::Right);
}

void UIManager::storyHud(UiContext& c) {
    const StoryView& v = c.story;
    if (!v.playing) return;
    const float s = m_s;
    if (!c.missions.active()) { // races have the panel of the races
        const float w = clamp(std::max(m_draw.width(Font::Head, 34 * s, v.title) + (v.value.empty() ? 60 : 270) * s, m_draw.width(Font::Text, 20 * s, v.goal) + 60 * s), 460 * s, m_w - 760 * s), x = m_w / 2 - w / 2, y = 40 * s;
        const Colour k = v.warn && v.bar > 0.02f ? kRed : kAccent;
        m_draw.box(x, y, w, 104 * s, kPanel, 12 * s);
        m_draw.box(x, y, 6 * s, 104 * s, k, 3 * s);
        m_draw.text(Font::Head, 34 * s, x + 28 * s, y + 20 * s, v.title, kWhite);
        m_draw.text(Font::Text, 20 * s, x + 28 * s, y + 62 * s, v.goal, v.warn && v.bar > 0.02f ? kAmber : kSoft);
        if (!v.value.empty()) m_draw.digits(Font::Head, 34 * s, x + w - 26 * s, y + 20 * s, v.value, v.warn && v.bar < 0 ? kRed : kWhite, Align::Right);
        if (v.bar >= 0) {
            m_draw.box(x + 28 * s, y + 91 * s, w - 56 * s, 5 * s, Colour{1, 1, 1, 0.15f}, 2.5f * s);
            if (v.bar > 0.005f) m_draw.box(x + 28 * s, y + 91 * s, std::max((w - 56 * s) * saturate(v.bar), 5 * s), 5 * s, v.warn ? kRed : kGreen, 2.5f * s);
        }
    }
    const float most = 2.6f + float(v.radioText.size()) * 0.036f;
    if (v.radioAge < most && !v.radioText.empty()) { // somebody on the phone
        const float a = saturate(v.radioAge * 5) * saturate((most - v.radioAge) * 3), wide = m_w - 900 * s;
        std::vector<std::string> rows(1);
        std::string word;
        for (size_t i = 0; i <= v.radioText.size(); i++) {
            if (i < v.radioText.size() && v.radioText[i] != ' ') {
                word += v.radioText[i];
                continue;
            }
            if (!rows.back().empty() && m_draw.width(Font::Strong, 24 * s, rows.back() + " " + word) > wide) rows.push_back(word);
            else rows.back() += (rows.back().empty() ? "" : " ") + word;
            word.clear();
        }
        float w = 0;
        for (const std::string& r : rows) w = std::max(w, m_draw.width(Font::Strong, 24 * s, r));
        const float h = (52 + 32 * float(rows.size())) * s, x = m_w / 2 - (w + 110 * s) / 2, y = m_h - 236 * s - h;
        const Colour k = Colour::hex(v.radioColour);
        m_draw.box(x, y, w + 110 * s, h, Colour::hex(0x0A0E14, 0.84f * a), 14 * s);
        m_draw.disc(x + 42 * s, y + h / 2, 24 * s, k.fade(0.22f * a)); // a telephone that sounds
        for (int i = 0; i < 4; i++) {
            const float high = (6 + 12 * std::fabs(std::sin(v.radioAge * (5.0f + float(i) * 1.7f) + float(i)))) * s;
            m_draw.box(x + (31 + float(i) * 6.5f) * s, y + h / 2 - high / 2, 3.5f * s, high, k.fade(a), 1.7f * s);
        }
        m_draw.text(Font::Strong, 18 * s, x + 84 * s, y + 14 * s, v.radioWho, k.fade(a), Align::Left, s);
        for (size_t i = 0; i < rows.size(); i++) m_draw.text(Font::Strong, 24 * s, x + 84 * s, y + (42 + 32 * float(i)) * s, rows[i], kWhite.fade(a));
    }
}

} // namespace gcs
