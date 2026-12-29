// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Exit status survives even when the process exits before GTK reads its pipe.
typedef enum {
    HOST_OK,
    HOST_FAILED,
    HOST_USAGE,
    HOST_BUSY,
    HOST_CONFIG,
    HOST_PORTAL,
    HOST_PORTAL_MODES,
    HOST_PERMISSION,
    HOST_CONTROL,
    HOST_CAPTURE,
    HOST_RESOLUTION,
    HOST_PORT,
    HOST_NETWORK = 12, // Retried by afardesk.service
    HOST_PAIRING,
    HOST_NO_RESTORE,
    HOST_KEYBOARD,
    HOST_DIRECT_ONLY
} HostStatus;
