#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../runtime/nvn/output_scale.h"
#include "../runtime/settings.h"

#define CHECK(c)                                                                            \
    do {                                                                                    \
        if (!(c)) {                                                                         \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                    \
            exit(1);                                                                        \
        }                                                                                   \
    } while (0)

FILE *g_log = NULL;
void rt_log(const char *fmt, ...) { (void)fmt; }
const char *const g_tunic_colours[N_TUNIC_COLOURS] = {[0 ... N_TUNIC_COLOURS - 1] = "Default"};
const char *const g_heart_colours[N_HEART_COLOURS] = {[0 ... N_HEART_COLOURS - 1] = "Default"};
bool bind_settings_load(const char *k, const char *v) { (void)k; (void)v; return false; }
bool cheatvm_settings_load(const char *k, const char *v) { (void)k; (void)v; return false; }
void bind_settings_save(FILE *f) { (void)f; }
void cheatvm_settings_save(FILE *f) { (void)f; }

int main(void) {
    char tmp[256], prev_cwd[512];
    CHECK(getcwd(prev_cwd, sizeof prev_cwd) != NULL);
    snprintf(tmp, sizeof tmp, "/tmp/engage_settings_test_%d", (int)getpid());
    char cmd[320];
    snprintf(cmd, sizeof cmd, "rm -rf '%s' && mkdir -p '%s'", tmp, tmp);
    CHECK(system(cmd) == 0);
    CHECK(chdir(tmp) == 0);

    // Child process 1: the file as RecompLauncher edits it (recomplauncher.json settings): its keys as `key = value`
    // or `key=value`, next to a comment and a key the game doesn't know
    FILE *ini = fopen("fe3hrecomp.ini", "w");
    CHECK(ini != NULL);
    fputs("# written line by line\nfullscreen = 1\nengage_fps=30\nresolution = 2x\nupscaler = bilinear\n"
          "antialias = smaa\nshader_wait = full\nshow_fps = 1\nvolume = 0.35\nreverb = 0\nmovie_audio = 0\n"
          "language = zh-TW\nvibration = on\nvibration_strength = 200\nsomniel_outfits = 1\nsmooth_portraits = 1\n"
          "not_a_setting = 5\nmouse_camera = always\nmouse_sensitivity = 2.75\nmouse_invert = 1\npad_menu_combo = 0\n",
          ini);
    fclose(ini);
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        settings_load();
        CHECK(g_settings.fullscreen && g_settings.engage_fps == 30 && g_settings.res_mode == 2);
        CHECK(g_settings.upscaler == UPSCALE_BILINEAR && g_settings.antialias == AA_SMAA);
        CHECK(g_settings.shader_wait == SHADER_WAIT_FULL && g_settings.show_fps);
        CHECK(g_settings.volume > 0.349f && g_settings.volume < 0.351f && !g_settings.reverb && !g_settings.movie_audio);
        CHECK(!strcmp(settings_language(), "zh-TW"));
        CHECK(g_settings.vibration == VIBRATION_ON && g_settings.vibration_strength == VIBRATION_STRONG);
        CHECK(g_settings.somniel_outfits && g_settings.smooth_portraits);
        CHECK(g_settings.mouse_cam == MOUSE_CAM_ALWAYS && g_settings.mouse_sens == 2.75f && g_settings.mouse_invert);
        CHECK(!g_settings.pad_menu_combo);
        _exit(0);
    }
    int status = 0;
    CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(remove("fe3hrecomp.ini") == 0);

    // Child process 2: save custom settings to fe3hrecomp.ini
    pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        settings_load();
        g_settings.pad_menu_combo = false;
        g_settings.upscaler = UPSCALE_INTEGER;
        g_settings.engage_fps = 30;
        g_settings.smooth_portraits = true;
        settings_save();
        _exit(0);
    }
    CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);

    // Parent process (fresh settings_load static guard): load and verify persistence
    g_settings.pad_menu_combo = true;
    g_settings.upscaler = UPSCALE_BILINEAR;
    g_settings.engage_fps = 60;
    g_settings.smooth_portraits = false;
    settings_load();
    CHECK(g_settings.smooth_portraits == true);
    CHECK(g_settings.pad_menu_combo == false);
    CHECK(g_settings.upscaler == UPSCALE_INTEGER);
    CHECK(g_settings.engage_fps == 30);

    // Integer scaling viewport check: 640x360 into 1280x720 -> exact 2x centered
    float crop[4] = {0, 0, 1, 1};
    double vx = 0, vy = 0, vw = 1280, vh = 720;
    g_settings.res_mode = RES_Q50;
    CHECK(output_integer_viewport(640, 360, crop, &vx, &vy, &vw, &vh));
    CHECK(vx == 0 && vy == 0 && vw == 1280 && vh == 720);

    // Non-multiple: 800x450 into 1280x720 -> 1x centered with bars (240, 135, 800, 450)
    vx = 0; vy = 0; vw = 1280; vh = 720;
    float crop2[4] = {0, 0, 1, 1};
    CHECK(output_integer_viewport(800, 450, crop2, &vx, &vy, &vw, &vh));
    CHECK(vx == 240 && vy == 135 && vw == 800 && vh == 450);

    // Dynamic resolution disables integer snapping
    g_settings.res_mode = RES_DYNAMIC;
    CHECK(!output_integer_viewport(640, 360, crop, &vx, &vy, &vw, &vh));

    CHECK(chdir(prev_cwd) == 0);
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", tmp);
    (void)system(cmd);
    printf("PASS test_settings\n");
    return 0;
}
