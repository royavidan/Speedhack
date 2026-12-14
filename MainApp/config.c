#include "config.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BOOL ConfigFileExists(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static BOOL ResolveConfigPath(char* outPath, size_t maxLen, char* primaryPath, size_t primaryMaxLen) {
    char exePath[MAX_PATH] = { 0 };
    char exeDir[MAX_PATH] = { 0 };
    char candidate[MAX_PATH * 2] = { 0 };

    if (primaryPath && primaryMaxLen > 0) {
        primaryPath[0] = '\0';
    }

    if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0) {
        memcpy(exeDir, exePath, MAX_PATH);
        exeDir[MAX_PATH - 1] = '\0';
        char* lastSlash = strrchr(exeDir, '\\');
        if (!lastSlash) lastSlash = strrchr(exeDir, '/');
        if (lastSlash) *lastSlash = '\0';

        /* 1. Next to the executable */
        snprintf(candidate, sizeof(candidate), "%s\\%s", exeDir, CONFIG_FILENAME);
        if (primaryPath && primaryMaxLen > 0) {
            snprintf(primaryPath, primaryMaxLen, "%s", candidate);
        }
        if (ConfigFileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outPath, NULL) > 0) {
            return TRUE;
        }

        /* 2. Parent directory (repo root when running from MainApp/) */
        snprintf(candidate, sizeof(candidate), "%s\\..\\%s", exeDir, CONFIG_FILENAME);
        if (ConfigFileExists(candidate) && GetFullPathNameA(candidate, (DWORD)maxLen, outPath, NULL) > 0) {
            return TRUE;
        }
    }

    /* 3. Current working directory */
    if (ConfigFileExists(CONFIG_FILENAME) && GetFullPathNameA(CONFIG_FILENAME, (DWORD)maxLen, outPath, NULL) > 0) {
        return TRUE;
    }

    return FALSE;
}

static char* TrimWhitespace(char* s) {
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

static BOOL ParseBoolValue(const char* val, BOOL* outBool) {
    if (!val || !val[0]) return FALSE;
    if (_stricmp(val, "1") == 0 || _stricmp(val, "true") == 0 ||
        _stricmp(val, "yes") == 0 || _stricmp(val, "on") == 0) {
        *outBool = TRUE;
        return TRUE;
    }
    if (_stricmp(val, "0") == 0 || _stricmp(val, "false") == 0 ||
        _stricmp(val, "no") == 0 || _stricmp(val, "off") == 0) {
        *outBool = FALSE;
        return TRUE;
    }
    return FALSE;
}

static BOOL ParseDoubleValue(const char* val, double* outDouble) {
    if (!val || !val[0]) return FALSE;
    char* endPtr = NULL;
    double v = strtod(val, &endPtr);
    if (endPtr == val || *endPtr != '\0') {
        return FALSE;
    }
    *outDouble = v;
    return TRUE;
}

static BOOL ParseLongValue(const char* val, long* outLong) {
    if (!val || !val[0]) return FALSE;
    char* endPtr = NULL;
    long v = strtol(val, &endPtr, 0);
    if (endPtr == val || *endPtr != '\0') {
        return FALSE;
    }
    *outLong = v;
    return TRUE;
}

typedef struct {
    const char* name;
    UINT vk;
} KeyNameEntry;

static const KeyNameEntry g_namedKeys[] = {
    { "BACKSPACE",   VK_BACK },
    { "BACK",        VK_BACK },
    { "TAB",         VK_TAB },
    { "ENTER",       VK_RETURN },
    { "RETURN",      VK_RETURN },
    { "PAUSE",       VK_PAUSE },
    { "CAPSLOCK",    VK_CAPITAL },
    { "ESC",         VK_ESCAPE },
    { "ESCAPE",      VK_ESCAPE },
    { "SPACE",       VK_SPACE },
    { "PAGEUP",      VK_PRIOR },
    { "PGUP",        VK_PRIOR },
    { "PAGEDOWN",    VK_NEXT },
    { "PGDN",        VK_NEXT },
    { "END",         VK_END },
    { "HOME",        VK_HOME },
    { "LEFT",        VK_LEFT },
    { "UP",          VK_UP },
    { "RIGHT",       VK_RIGHT },
    { "DOWN",        VK_DOWN },
    { "PRINTSCREEN", VK_SNAPSHOT },
    { "PRTSC",       VK_SNAPSHOT },
    { "INSERT",      VK_INSERT },
    { "INS",         VK_INSERT },
    { "DELETE",      VK_DELETE },
    { "DEL",         VK_DELETE },
    { "NUMPAD0",     VK_NUMPAD0 },
    { "NUMPAD1",     VK_NUMPAD1 },
    { "NUMPAD2",     VK_NUMPAD2 },
    { "NUMPAD3",     VK_NUMPAD3 },
    { "NUMPAD4",     VK_NUMPAD4 },
    { "NUMPAD5",     VK_NUMPAD5 },
    { "NUMPAD6",     VK_NUMPAD6 },
    { "NUMPAD7",     VK_NUMPAD7 },
    { "NUMPAD8",     VK_NUMPAD8 },
    { "NUMPAD9",     VK_NUMPAD9 },
    { "MULTIPLY",    VK_MULTIPLY },
    { "ADD",         VK_ADD },
    { "SUBTRACT",    VK_SUBTRACT },
    { "DECIMAL",     VK_DECIMAL },
    { "DIVIDE",      VK_DIVIDE },
    { "NUMLOCK",     VK_NUMLOCK },
    { "SCROLLLOCK",  VK_SCROLL },
    { "PLUS",        VK_OEM_PLUS },
    { "OEM_PLUS",    VK_OEM_PLUS },
    { "MINUS",       VK_OEM_MINUS },
    { "OEM_MINUS",   VK_OEM_MINUS },
    { "COMMA",       VK_OEM_COMMA },
    { "PERIOD",      VK_OEM_PERIOD },
};

static UINT ParseSingleKeyToken(const char* tok) {
    if (!tok || !tok[0]) {
        return 0;
    }

    /* Single alphanumeric character A-Z or 0-9 */
    if (tok[1] == '\0') {
        unsigned char c = (unsigned char)toupper((unsigned char)tok[0]);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            return (UINT)c;
        }
    }

    /* Function keys F1..F24 */
    if ((tok[0] == 'F' || tok[0] == 'f') && isdigit((unsigned char)tok[1])) {
        char* endPtr = NULL;
        long fnum = strtol(tok + 1, &endPtr, 10);
        if (endPtr != (tok + 1) && *endPtr == '\0' && fnum >= 1 && fnum <= 24) {
            return (UINT)(VK_F1 + (fnum - 1));
        }
    }

    /* Named keys */
    for (size_t i = 0; i < sizeof(g_namedKeys) / sizeof(g_namedKeys[0]); ++i) {
        if (_stricmp(tok, g_namedKeys[i].name) == 0) {
            return g_namedKeys[i].vk;
        }
    }

    /* Explicit numeric VK code (hex 0x.. or decimal 1..254) */
    char* endPtr = NULL;
    long num = strtol(tok, &endPtr, 0);
    if (endPtr != tok && *endPtr == '\0' && num >= 1 && num <= 254) {
        return (UINT)num;
    }

    return 0;
}

static BOOL ParseHotkeyBinding(const char* val, HotkeyBinding* outBinding) {
    if (!val || !val[0] || !outBinding) {
        return FALSE;
    }

    char copy[128] = { 0 };
    snprintf(copy, sizeof(copy), "%s", val);

    UINT modifiers = 0;
    UINT vk = 0;

    char* cursor = copy;
    while (cursor && *cursor) {
        char* plus = strchr(cursor, '+');
        if (plus) {
            *plus = '\0';
        }
        char* tok = TrimWhitespace(cursor);
        if (tok[0] != '\0') {
            if (_stricmp(tok, "CTRL") == 0 || _stricmp(tok, "CONTROL") == 0) {
                modifiers |= MOD_CONTROL;
            } else if (_stricmp(tok, "ALT") == 0) {
                modifiers |= MOD_ALT;
            } else if (_stricmp(tok, "SHIFT") == 0) {
                modifiers |= MOD_SHIFT;
            } else if (_stricmp(tok, "WIN") == 0 || _stricmp(tok, "SUPER") == 0) {
                modifiers |= MOD_WIN;
            } else {
                UINT parsedVk = ParseSingleKeyToken(tok);
                if (parsedVk == 0) {
                    return FALSE;
                }
                vk = parsedVk;
            }
        }
        cursor = plus ? (plus + 1) : NULL;
    }

    if (vk == 0) {
        return FALSE;
    }

    outBinding->vk = vk;
    outBinding->modifiers = modifiers;
    snprintf(outBinding->label, sizeof(outBinding->label), "%s", val);
    return TRUE;
}

void ConfigSetDefaults(AppConfig* cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));

    cfg->keyToggleInject.vk = VK_F20;
    cfg->keyToggleInject.modifiers = 0;
    snprintf(cfg->keyToggleInject.label, sizeof(cfg->keyToggleInject.label), "F20");

    cfg->keySpeedUp.vk = VK_F21;
    cfg->keySpeedUp.modifiers = 0;
    snprintf(cfg->keySpeedUp.label, sizeof(cfg->keySpeedUp.label), "F21");

    cfg->keySpeedDown.vk = VK_F22;
    cfg->keySpeedDown.modifiers = 0;
    snprintf(cfg->keySpeedDown.label, sizeof(cfg->keySpeedDown.label), "F22");

    cfg->keyAgyShortcut.vk = VK_F19;
    cfg->keyAgyShortcut.modifiers = 0;
    snprintf(cfg->keyAgyShortcut.label, sizeof(cfg->keyAgyShortcut.label), "F19");

    cfg->speedStep = 0.25;
    cfg->initialSpeed = 2.0;

    cfg->overlayEnabled = FALSE;
    cfg->overlayDurationMs = 2000;
    cfg->overlayAlpha = 220;
    cfg->overlayWidth = 340;
    cfg->overlayHeight = 64;
    cfg->overlayTopOffset = 28;

    cfg->agyHotkeyEnabled = TRUE;

    cfg->debounceMs = 180;
    cfg->pollIntervalMs = 25;
}

BOOL ConfigLoad(AppConfig* cfg, char* errBuf, size_t errBufSize) {
    if (!cfg) return FALSE;
    ConfigSetDefaults(cfg);

    char resolvedPath[MAX_PATH] = { 0 };
    char primaryPath[MAX_PATH] = { 0 };
    if (!ResolveConfigPath(resolvedPath, sizeof(resolvedPath), primaryPath, sizeof(primaryPath))) {
        if (errBuf && errBufSize > 0) {
            snprintf(
                errBuf,
                errBufSize,
                "Required configuration file '%s' was not found.\n\n"
                "Expected location:\n%s\n"
                "(or in the repository root / current working directory).",
                CONFIG_FILENAME,
                primaryPath[0] ? primaryPath : CONFIG_FILENAME
            );
        }
        return FALSE;
    }

    FILE* fp = fopen(resolvedPath, "r");
    if (!fp) {
        if (errBuf && errBufSize > 0) {
            snprintf(
                errBuf,
                errBufSize,
                "Failed to open configuration file:\n%s",
                resolvedPath
            );
        }
        return FALSE;
    }

    snprintf(cfg->loadedPath, sizeof(cfg->loadedPath), "%s", resolvedPath);

    char line[512];
    BOOL firstLine = TRUE;
    while (fgets(line, sizeof(line), fp) != NULL) {
        char* p = line;
        /* Strip UTF-8 BOM if present */
        if (firstLine) {
            firstLine = FALSE;
            if ((unsigned char)p[0] == 0xEF &&
                (unsigned char)p[1] == 0xBB &&
                (unsigned char)p[2] == 0xBF) {
                p += 3;
            }
        }

        p = TrimWhitespace(p);
        if (p[0] == '\0' || p[0] == '#' || p[0] == '!' || p[0] == ';') {
            continue;
        }

        char* eq = strchr(p, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        char* key = TrimWhitespace(p);
        char* val = TrimWhitespace(eq + 1);

        if (_stricmp(key, "key.toggle.inject") == 0) {
            ParseHotkeyBinding(val, &cfg->keyToggleInject);
        } else if (_stricmp(key, "key.speed.up") == 0) {
            ParseHotkeyBinding(val, &cfg->keySpeedUp);
        } else if (_stricmp(key, "key.speed.down") == 0) {
            ParseHotkeyBinding(val, &cfg->keySpeedDown);
        } else if (_stricmp(key, "key.agy.shortcut") == 0) {
            ParseHotkeyBinding(val, &cfg->keyAgyShortcut);
        } else if (_stricmp(key, "speed.step") == 0) {
            double d = 0.0;
            if (ParseDoubleValue(val, &d) && d > 0.0) {
                cfg->speedStep = d;
            }
        } else if (_stricmp(key, "initial.speed") == 0) {
            double d = 0.0;
            if (ParseDoubleValue(val, &d) && d >= 0.0) {
                cfg->initialSpeed = d;
            }
        } else if (_stricmp(key, "overlay.enabled") == 0) {
            BOOL b = FALSE;
            if (ParseBoolValue(val, &b)) {
                cfg->overlayEnabled = b;
            }
        } else if (_stricmp(key, "overlay.duration.ms") == 0) {
            long v = 0;
            if (ParseLongValue(val, &v) && v >= 100 && v <= 60000) {
                cfg->overlayDurationMs = (DWORD)v;
            }
        } else if (_stricmp(key, "overlay.alpha") == 0) {
            long v = 0;
            if (ParseLongValue(val, &v) && v >= 1 && v <= 255) {
                cfg->overlayAlpha = (BYTE)v;
            }
        } else if (_stricmp(key, "overlay.width") == 0) {
            long v = 0;
            if (ParseLongValue(val, &v) && v >= 80 && v <= 2000) {
                cfg->overlayWidth = (int)v;
            }
        } else if (_stricmp(key, "overlay.height") == 0) {
            long v = 0;
            if (ParseLongValue(val, &v) && v >= 24 && v <= 500) {
                cfg->overlayHeight = (int)v;
            }
        } else if (_stricmp(key, "overlay.top.offset") == 0) {
            long v = 0;
            if (ParseLongValue(val, &v) && v >= 0 && v <= 2000) {
                cfg->overlayTopOffset = (int)v;
            }
        } else if (_stricmp(key, "agy.hotkey.enabled") == 0) {
            BOOL b = FALSE;
            if (ParseBoolValue(val, &b)) {
                cfg->agyHotkeyEnabled = b;
            }
        } else if (_stricmp(key, "debounce.ms") == 0) {
            long v = 0;
            if (ParseLongValue(val, &v) && v >= 0 && v <= 5000) {
                cfg->debounceMs = (DWORD)v;
            }
        } else if (_stricmp(key, "poll.interval.ms") == 0) {
            long v = 0;
            if (ParseLongValue(val, &v) && v >= 5 && v <= 1000) {
                cfg->pollIntervalMs = (DWORD)v;
            }
        }
    }

    fclose(fp);
    return TRUE;
}
