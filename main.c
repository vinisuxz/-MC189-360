
#include <stdbool.h>
#include <stdint.h>

#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/splash.h"

#define CLEAR_ARGB 0xFF183060
#define BUFFERS 2
#define SWAP_INTERVAL 1
#define BEGIN_TIMEOUT_MS 5000

int main(void)
{
    xsdk_log_write("MC189_360: starting");

    NTSTATUS status = xsdk_splash_show(1500);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("Splash error: 0x%08X", (unsigned)status);
    }

    status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("GPU error: 0x%08X", (unsigned)status);
        return 1;
    }

    uint32_t width = 0;
    uint32_t height = 0;

    status = xsdk_present_open(
        XSDK_DISPLAY_720P,
        BUFFERS,
        SWAP_INTERVAL,
        &width,
        &height
    );

    if (!NT_SUCCESS(status)) {
        xsdk_log_write("Display error: 0x%08X", (unsigned)status);
        xsdk_gpu_close();
        return 1;
    }

    xsdk_log_write(
        "Display opened: %ux%u",
        (unsigned)width,
        (unsigned)height
    );

    while (true) {
        INPUT_STATE input = {0};

        if (XamInputGetState(0, 0, &input) == ERROR_SUCCESS &&
            (input.gamepad.buttons & INPUT_GAMEPAD_BACK)) {
            break;
        }

        uint32_t address = 0;

        status = xsdk_present_begin(
            &address,
            BEGIN_TIMEOUT_MS
        );

        if (!NT_SUCCESS(status)) {
            xsdk_log_write(
                "Present error: 0x%08X",
                (unsigned)status
            );
            break;
        }

        xsdk_gpu_resolve(
            address,
            width,
            height,
            CLEAR_ARGB
        );

        xsdk_present_end();
    }

    xsdk_present_close();
    xsdk_gpu_close();

    xsdk_log_write("MC189_360: finished");

    return 0;
}
