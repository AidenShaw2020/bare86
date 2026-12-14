/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_INSTALL_DISPLAY_H
#define BARE86_INSTALL_DISPLAY_H
enum { PANEL = 0, TRACK = 1, MUTED = 2, CYAN = 3, WHITE = 4, WARNING = 5,
       KEY_UP = 256, KEY_DOWN, UPDATE = 100, CANCEL = 101, DIAGNOSTICS = 102, RESTART = 103, FTP_SETUP = 104 };
static void rectangle(unsigned x, unsigned y, unsigned w, unsigned h, unsigned color);
static void caption(unsigned row, unsigned center, const char *text, unsigned color);
static void line(unsigned row, const char *text, unsigned color)
{
    caption(row, 40, text, color);
}
static char *append(char *p, const char *text)
{
    while (*text)
        *p++ = *text++;
    *p = 0;
    return p;
}

static char *number_text(char *p, unsigned value)
{
    if (value >= 10)
        p = number_text(p, value / 10);
    *p++ = '0' + value % 10;
    *p = 0;
    return p;
}

static void clear_panel(void)
{
    rectangle(0, 320, 80, 160, PANEL);
}

static void bar(unsigned percent)
{
    rectangle(3, 458, 74, 8, TRACK);
    if (percent)
        rectangle(3, 458, (74 * percent + 50) / 100, 8, CYAN);
}

static void message(const char *title, const char *detail, unsigned percent)
{
    clear_panel();
    line(23, title, WHITE);
    line(25, detail, MUTED);
    bar(percent);
}

static unsigned key(void);

static void popup(const char *title)
{
    clear_panel();
    rectangle(1, 320, 78, 160, TRACK);
    rectangle(2, 322, 76, 156, PANEL);
    line(21, title, CYAN);
}

static void button(unsigned center, const char *name, bool focus)
{
    unsigned ink = focus ? WARNING : TRACK;
    rectangle(center - 11, 443, 22, 26, ink);
    rectangle(center - 10, 445, 20, 22, PANEL);
    caption(28, center, name, focus ? WARNING : WHITE);
}

/* No letter accelerators. Every confirmation starts with Cancel selected. */
static unsigned buttons(const char *first, const char *second, const char *third)
{
    unsigned n = third ? 3 : second ? 2 : 1;
    unsigned sel = 0;
    const char *names[] = {first, second, third};
    for (;;) {
        for (unsigned i = 0; i < n; ++i)
            button(40 + 24*i - (n-1)*12, names[i], i == sel);
        unsigned c = key();
        if (!c || c == 27) return 0;
        if (c == 13) return sel;
        if (c == KEY_UP && sel) --sel;
        if (c == KEY_DOWN && sel+1 < n) ++sel;
    }
}

static inline unsigned select_update(char *names, unsigned stride, unsigned count)
{
    unsigned sel = 0;
    for (;;) {
        clear_panel();
        line(20, "Choose a Bare86 installation", CYAN);
        unsigned first = sel == count ? (count-1)/5*5 : sel/5*5;
        for (unsigned i = first; i < count && i < first+5; ++i)
            line(22 + i - first, names + i*stride, i == sel ? WARNING : WHITE);
        button(40, "Cancel", sel == count);
        unsigned c = key();
        if (c == 27 || !c) return count;
        if (c == 13) return sel;
        if (c == KEY_UP || c == KEY_DOWN)
            sel = (sel + (c == KEY_UP ? count : 1)) % (count+1);
    }
}

static inline unsigned update_action(const char *name, bool update, bool restore)
{
    popup(name);
    line(24, "Choose an action", WHITE);
    unsigned action = buttons("Cancel", update ? "Update" : "Restore", update && restore ? "Restore" : 0);
    if (!action) return 0;
    bool rollback = !update || action == 2;
    popup(name);
    line(24, rollback ? "Restore the previous runtime?" : "Update the Bare86 runtime?", WARNING);
    return buttons("Cancel", rollback ? "Restore" : "Update", 0) ? (rollback ? 2 : 1) : 0;
}

#endif
