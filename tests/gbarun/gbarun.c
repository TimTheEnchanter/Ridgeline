/* SPDX-License-Identifier: MIT */
/* Runs a GBA ROM without a window, following a script, for tests. Built on mGBA.
 *
 *     gbarun GAME.gba SCRIPT        or feed it lines on standard input
 *
 *     run N [KEYS]       N screen frames, holding keys such as UP+A
 *     shot FILE.ppm      save the screen
 *     peek ADDR LABEL    print a word of memory: ADDR LABEL VALUE
 *     poke ADDR VALUE    write a word (ADDR in hex, VALUE in decimal or 0x...)
 *     dump ADDR LEN FILE save memory
 *     hash ADDR LEN N    run N frames, printing a hash of that memory after each
 *     audio FILE|off     record sound: 16-bit stereo at 32768 Hz
 *     video FILE|off     record every second frame: 240x160, 4 bytes a pixel
 *     prof N             run N instructions; print the cycles spent at each address
 *
 * Anything a ROM does wrong, such as touching memory that is not there, is printed
 * on standard error. */
#include <mgba/core/blip_buf.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/gba/core.h>
#include <mgba/internal/arm/arm.h>
#include <mgba/internal/gba/gba.h>
#include <mgba-util/vfs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static color_t screen[240 * 160];
static FILE *audio, *video;
static int frames;

static void log_it(struct mLogger *logger, int category, enum mLogLevel level, const char *format, va_list args)
{
    (void)logger; (void)category;
    if (level & (mLOG_FATAL | mLOG_ERROR | mLOG_GAME_ERROR)) {
        vfprintf(stderr, format, args);
        fputc('\n', stderr);
    }
}

static void frame(struct mCore *core)
{
    static short samples[4096][2];
    struct blip_t *left = core->getAudioChannel(core, 0), *right = core->getAudioChannel(core, 1);
    core->runFrame(core);
    for (int n = blip_samples_avail(left); n > 0; n -= 4096) {
        const int k = n > 4096 ? 4096 : n;
        blip_read_samples(left, &samples[0][0], k, 1);
        blip_read_samples(right, &samples[0][1], k, 1);
        if (audio) fwrite(samples, 4, (size_t)k, audio);
    }
    if (video && ++frames % 2 == 0) fwrite(screen, 4, 240 * 160, video);
}

static unsigned keys_from(char *names)
{
    static const char *const name[10] = { "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L" };
    unsigned keys = 0;
    for (char *t = strtok(names, "+"); t; t = strtok(0, "+"))
        for (int i = 0; i < 10; i++)
            if (!strcmp(t, name[i])) keys |= 1u << i;
    return keys;
}

static void profile(struct mCore *core, long steps)
{
    static unsigned fast[0x2000], rom[0x8000];
    struct GBA *gba = core->board;
    unsigned long total = 0, in_rom = 0;
    memset(fast, 0, sizeof fast);
    memset(rom, 0, sizeof rom);
    for (; steps > 0; steps--) {
        const unsigned pc = (unsigned)gba->cpu->gprs[15] - (gba->cpu->executionMode == MODE_ARM ? 8 : 4);
        const int32_t before = mTimingCurrentTime(&gba->timing);
        unsigned took;
        core->step(core);
        took = (unsigned)(mTimingCurrentTime(&gba->timing) - before);
        total += took;
        if (pc >> 24 == 3) fast[(pc & 0x7FFF) / 4] += took;
        else {
            in_rom += took;
            if (pc >> 24 == 8 && (pc & 0xFFFFFF) < 0x20000) rom[(pc & 0xFFFFFF) / 4] += took;
        }
    }
    printf("total %lu rom %lu\n", total, in_rom);
    for (unsigned i = 0; i < 0x8000; i++) if (rom[i]) printf("P %x %u\n", 0x8000000 + i * 4, rom[i]);
    for (unsigned i = 0; i < 0x2000; i++) if (fast[i]) printf("P %x %u\n", 0x3000000 + i * 4, fast[i]);
}

static FILE *reopen(FILE *old, const char *name)
{
    if (old) fclose(old);
    return strcmp(name, "off") ? fopen(name, "wb") : 0;
}

int main(int argc, char **argv)
{
    static struct mLogger logger = { .log = log_it };
    struct mCore *core;
    FILE *script;
    char line[512];
    if (argc < 2) { fprintf(stderr, "usage: gbarun GAME.gba [SCRIPT]\n"); return 2; }
    setvbuf(stdout, 0, _IOLBF, 0);
    mLogSetDefaultLogger(&logger);
    core = GBACoreCreate();
    core->init(core);
    mCoreInitConfig(core, 0);
    core->setVideoBuffer(core, screen, 240);
    if (!mCoreLoadFile(core, argv[1])) { fprintf(stderr, "cannot load %s\n", argv[1]); return 1; }
    core->setAudioBufferSize(core, 2048);
    core->reset(core);
    for (int i = 0; i < 2; i++) blip_set_rates(core->getAudioChannel(core, i), core->frequency(core), 32768);
    script = argc > 2 ? fopen(argv[2], "r") : stdin;
    if (!script) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }

    while (fgets(line, sizeof line, script)) {
        char what[32] = "", a[200] = "", b[200] = "", c[200] = "";
        sscanf(line, "%31s %199s %199s %199s", what, a, b, c);
        const unsigned at = (unsigned)strtoul(a, 0, 16);
        if (!strcmp(what, "run")) {
            core->setKeys(core, keys_from(b));
            for (int i = atoi(a); i > 0; i--) frame(core);
        } else if (!strcmp(what, "shot")) {
            FILE *f = fopen(a, "wb");
            if (!f) { fprintf(stderr, "cannot write %s\n", a); return 1; }
            fprintf(f, "P6 240 160 255\n");
            for (int i = 0; i < 240 * 160; i++)
                for (int k = 0; k < 24; k += 8) fputc((int)(screen[i] >> k & 255), f);
            fclose(f);
        } else if (!strcmp(what, "peek")) {
            printf("%s %s %u\n", a, b, core->busRead32(core, at));
        } else if (!strcmp(what, "poke")) {
            core->busWrite32(core, at, (uint32_t)strtoul(b, 0, 0));
        } else if (!strcmp(what, "dump")) {
            FILE *f = fopen(c, "wb");
            if (!f) { fprintf(stderr, "cannot write %s\n", c); return 1; }
            for (int i = 0; i < atoi(b); i++) fputc((int)core->busRead8(core, at + (unsigned)i), f);
            fclose(f);
        } else if (!strcmp(what, "hash")) {
            for (int n = atoi(c); n > 0; n--) {
                unsigned h = 2166136261u;
                frame(core);
                for (int i = 0; i < atoi(b); i++) h = (h ^ core->busRead8(core, at + (unsigned)i)) * 16777619u;
                printf("H %u\n", h);
            }
        } else if (!strcmp(what, "audio")) audio = reopen(audio, a);
        else if (!strcmp(what, "video")) video = reopen(video, a);
        else if (!strcmp(what, "prof")) profile(core, atol(a));
    }
    if (audio) fclose(audio);
    if (video) fclose(video);
    return 0;
}
