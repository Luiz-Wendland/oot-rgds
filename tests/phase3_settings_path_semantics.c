#define _POSIX_C_SOURCE 200809L
#include "rgds_settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
    char root[] = "/tmp/opencode/rgds-phase3-settings-XXXXXX";
    if (!mkdtemp(root) || chdir(root)) return 1;
    if (strcmp(rgds_settings_default_path(), "options.txt")) return 2;
    if (mkdir("config", 0700)) return 3;
    if (strcmp(rgds_settings_default_path(), "config/options.txt")) return 4;
    if (rmdir("config")) return 5;
    if (strcmp(rgds_settings_default_path(), "options.txt")) return 6;
    if (mkdir("config", 0700)) return 7;
    if (rmdir("config")) return 8;
    /* The fixture only removes paths it created inside its private directory. */
    if (rmdir(root)) return 9;
    puts("PASS: default settings path follows config directory create/remove");
    return 0;
}
