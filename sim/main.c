#include <vantage/kernel/window_manager.h>
#include <SDL2/SDL.h>
#include "platform/storage_host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/display_sim.h"
#include "platform/net_sim.h"

void user_task(void);

int main(int argc, char* argv[]) {
    if (argc > 1 && (argc != 2 || (strcmp(argv[1], "--portrait") && strcmp(argv[1], "--landscape")))) {
        fprintf(stderr, "Usage: vantage_sim [--landscape | --portrait]\n");
        return 2;
    }

    const char* storage = getenv("VANTAGE_STORAGE_IMAGE");
    if (storage) {
        int result = sim_storage_open(storage, 0);
        if (result < 0) { fprintf(stderr, "Storage image mount failed (%d)\n", result); return 1; }
        if (result) fprintf(stderr, "Storage recovered one valid snapshot; inspect the image\n");
    }
    const char* usb = getenv("VANTAGE_USB_IMAGE");
    if (usb && sim_usb_open(usb) < 0) {
        fprintf(stderr, "Could not mount the read-only FAT32 USB image\n");
        return 1;
    }

    /* The simulator's Wi-Fi is a built-in virtual network, not the host's. */
    sim_net_attach();
    const char* ethernet = getenv("VANTAGE_SIM_ETHERNET");
    if (ethernet && !strcmp(ethernet, "1")) sim_net_set_cable(1);
    uint32_t mode = sim_load_display_mode();
    if (argc == 2) mode = !strcmp(argv[1], "--portrait") ? DISPLAY_MODE_PORTRAIT : DISPLAY_MODE_HORIZONTAL;
    uint32_t wide = mode == DISPLAY_MODE_HORIZONTAL;
    sim_enable_hd();
    env_Init(wide ? 800 : 480, wide ? 480 : 800);
    sim_set_coordinate_overlay(0);
    SDL_SetWindowTitle(SDL_GetWindowFromID(1), "Vantage OS");
    user_task();
    return 0;
}
