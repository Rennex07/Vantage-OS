#pragma once
#include <vantage/base.h>

enum {
    KEY_NONE,
    KEY_TEXT,
    KEY_ENTER,
    KEY_BACKSPACE,
    KEY_CLEAR,
    KEY_CANCEL,
    KEY_HOME,
    KEY_WORKSPACE
};
enum { KEY_WORKSPACE_OVERVIEW = 3, KEY_WORKSPACE_PREVIOUS, KEY_WORKSPACE_NEXT,
       KEY_WORKSPACE_SHOW, KEY_WORKSPACE_SCROLL_PREVIOUS, KEY_WORKSPACE_SCROLL_NEXT };

typedef struct {
    uint32_t type;
    uint32_t character; /* Printable ASCII for KEY_TEXT, zero-based for KEY_WORKSPACE. */
} KeyEvent;
