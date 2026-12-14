/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Startup artwork over the same dark status strip as the wyseDOS installer.
 * Both firmware adapters draw an logical grid with firmware-specific cell heights. */
#ifndef BARE86_INSTALL_UI_H
#define BARE86_INSTALL_UI_H
#include "install-display.h"

typedef struct {
    char label[77];
    InstallTarget kind;
    uint32_t identity;
    bool is4k;
    InstallIo disk;
    uint64_t last;
} Choice;

static unsigned key(void);
static void trace(const char *text);

static bool describe(Choice *item, const InstallIo *io, const InstallImage *image,
                     uint64_t last, uint8_t *scratch, const char *name)
{
    unsigned bytes = install_sector_size(image);
    item->disk = *io;
    item->last = last;
    if (install_local(image) && !volume_fits(bytes, image->sectors, last))
        return false;
    item->is4k = bytes == INSTALL_SECTOR_4K;
    if (!install_identity(io, last, bytes, scratch, &item->identity))
        return false;
    item->kind = install_target_kind(io, image, last, scratch);
    if (item->kind == INSTALL_INELIGIBLE)
        item->kind = INSTALL_OCCUPIED;
    uint64_t mib = bytes == INSTALL_SECTOR ? (last + 1) >> 11 : (last + 1) >> 8;
    char *p = append(item->label, name);  /* adapter supplies at most 28 characters */
    p = append(p, "   ");
    p = mib > UINT32_MAX ? append(p, ">4294967295") : number_text(p, (unsigned)mib);
    p = append(p, bytes == INSTALL_SECTOR ? " MiB   512B   " : " MiB   4Kn   ");
    append(p, item->kind == INSTALL_BLANK ? "Blank" :
              item->kind == INSTALL_RESUME ? "Interrupted" : "Contains data");
    return true;
}

static void progress_ui(bool checking, unsigned percent)
{
    if (!percent)
        message(checking ? "Checking the destination" : "Installing Bare86",
                checking ? "Checking for existing data" : "Writing and verifying the new filesystem", 0);
    char value[8];
    append(number_text(value, percent), "%");
    rectangle(37, 432, 6, 16, PANEL);
    line(27, value, CYAN);
    bar(percent);
}

/* Keep the selected row visible and redraw only the changed labels. */
static unsigned menu(const char *const *labels, unsigned n, unsigned row, unsigned step, unsigned sel)
{
    for (unsigned i = 0; i < n; ++i)
        line(row + step*i, labels[i], i == sel ? WARNING : WHITE);
    for (;;) {
        unsigned c = key();
        if (!c || c == 27) return CANCEL;
        if (c == 13) return sel;
        if (c != KEY_UP && c != KEY_DOWN) continue;
        line(row + step*sel, labels[sel], WHITE);
        sel = (sel + (c == KEY_UP ? n-1 : 1)) % n;
        line(row + step*sel, labels[sel], WARNING);
    }
}

static void installed_screen(void)
{
    popup("Installation verified");
    line(24, "Remove the USB drive before restarting.", WHITE);
    button(40, "Restart computer", true);
    trace("Bare86 installer: target installed and verified\n");
    while (key() != 13) { }
    trace("Bare86 installer: restart requested\n");
}

#include "setup/host.h"

static bool setup_ftp;

static unsigned choose(Choice *items, unsigned count, bool installed)
{
    unsigned order[9], n = 0;
    for (unsigned pass = 0; pass < 2; ++pass)
        for (unsigned i = 0; i < count; ++i)
            if ((items[i].kind == INSTALL_OCCUPIED) == pass) {
                if (items[i].kind == INSTALL_RESUME)
                    trace("Bare86 installer: resumable target\n");
                order[n++] = i;
            }
    const char *labels[5];
    unsigned total = 0;
    labels[total++] = "Install Bare86";
    if (installed) labels[total++] = "Update or restore";
    labels[total++] = "Hardware test";
    labels[total++] = "FTP server";
    labels[total++] = "Restart computer";
    for (;;) {
        clear_panel();
        if (installed) trace("Bare86 installer: update available\n");
        trace("Bare86 installer: main menu\n");
        if (!count) trace("Bare86 installer: no eligible target\n");
        unsigned page = menu(labels, total, installed ? 20 : 21, 2, 0);
        if (page == CANCEL) return CANCEL;
        if (page == 0) {
            unsigned selected = 0, painted = 99;
            for (;;) {
                unsigned start = selected == count ? (count ? (count-1)/5*5 : 0) : selected/5*5;
                if (painted != start) {
                    clear_panel();
                    line(20, "Choose a destination disk", CYAN);
                    if (!count) line(24, "No supported destination detected", WHITE);
                    painted = start;
                }
                for (unsigned i = start; i < count && i < start+5; ++i)
                    line(22 + i - start, items[order[i]].label, selected == i ? WARNING : WHITE);
                button(40, "Back", selected == count);
                trace("Bare86 installer: select target\n");
                unsigned c = key();
                if (!c || c == 27 || (c == 13 && selected == count)) break;
                if (c == KEY_UP || c == KEY_DOWN) {
                    selected = (selected + (c == KEY_UP ? count : 1)) % (count+1);
                    continue;
                }
                if (c != 13) continue;
                Choice *item = &items[order[selected]];
                trace(item->is4k ? "Bare86 installer: selected 4Kn target\n" :
                                   "Bare86 installer: selected 512B target\n");
                bool format = item->kind == INSTALL_OCCUPIED;
                popup(format ? "Format disk and install Bare86?" :
                      item->kind == INSTALL_RESUME ? "Resume installation?" : "Install Bare86?");
                line(23, item->label, WHITE);
                if (format) {
                    line(25, "All partitions and data on this disk will be lost.", WARNING);
                    trace("Bare86 installer: format option\n");
                }
                trace("Bare86 installer: confirm target\n");
                if (buttons("Cancel", format ? "Format and install" : "Install", 0))
                    return order[selected];
                trace("Bare86 installer: canceled\n");
                painted = 99;
            }
        } else if (page == total-1) {
            popup("Restart computer?");
            line(24, "Remove USB to boot from disk.", WHITE);
            trace("Bare86 installer: restart dialog\n");
            if (buttons("Cancel", "Restart", 0)) return RESTART;
        } else if (page == total-2) return FTP_SETUP;
        else return page == total-3 ? DIAGNOSTICS : UPDATE;
    }
}
#endif
