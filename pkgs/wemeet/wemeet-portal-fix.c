/*
 * wemeet-portal-fix.c
 *
 * LD_PRELOAD shim for WeMeet's Wayland screen sharing. It fixes two known
 * problems in the client, both visible at the libdbus layer:
 *
 * 1. Cursor mode. WeMeet asks xdg-desktop-portal for a screen cast with a
 *    hidden cursor, so shared screens have no mouse pointer. Intercept the
 *    portal's SelectSources method call and force cursor_mode=embedded (2).
 *
 * 2. Start/SelectSources race. WeMeet sends Start before the asynchronous
 *    SelectSources Response arrives; stock xdg-desktop-portal rejects that
 *    with "Sources not selected". After seeing SelectSources, hold a Start
 *    until the portal emits Request.Response (code 0), driving the D-Bus
 *    connection's dispatch from the blocked thread.
 *
 * Compile: cc -shared -fPIC -o libwemeet-portal-fix.so wemeet-portal-fix.c \
 *            $(pkg-config --cflags --libs dbus-1) -ldl
 * Usage: LD_PRELOAD=./libwemeet-portal-fix.so wemeet
 */

#define _GNU_SOURCE
#include <dbus/dbus.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PORTAL_DEST "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"
#define SCREENCAST_IFACE "org.freedesktop.portal.ScreenCast"
#define REQUEST_IFACE "org.freedesktop.portal.Request"
#define SELECT_SOURCES "SelectSources"
#define START_METHOD "Start"
#define RESPONSE_SIGNAL "Response"
#define CURSOR_EMBEDDED 2u

/* Give the user enough time to answer the portal picker. */
#define WAIT_TIMEOUT_MS 120000
#define DISPATCH_STEP_MS 50

static int debug_enabled(void)
{
    static int value = -1;
    if (value < 0) {
        value = getenv("WEMEET_PORTAL_FIX_DEBUG") != NULL;
    }
    return value;
}

#define LOG(...)                                                               \
    do {                                                                       \
        if (debug_enabled()) {                                                 \
            fprintf(stderr, "[wemeet-portal-fix] " __VA_ARGS__);               \
        }                                                                      \
    } while (0)

static void *must_dlsym(const char *symbol)
{
    dlerror();
    void *ptr = dlsym(RTLD_NEXT, symbol);
    const char *err = dlerror();
    if (err != NULL || ptr == NULL) {
        fprintf(stderr, "[wemeet-portal-fix] failed to resolve %s: %s\n",
                symbol, err != NULL ? err : "unknown error");
        abort();
    }
    return ptr;
}

static bool is_portal_method_call(DBusMessage *message, const char *member)
{
    if (message == NULL ||
        dbus_message_get_type(message) != DBUS_MESSAGE_TYPE_METHOD_CALL) {
        return false;
    }

    const char *m = dbus_message_get_member(message);
    const char *iface = dbus_message_get_interface(message);
    const char *path = dbus_message_get_path(message);
    const char *dest = dbus_message_get_destination(message);

    return m != NULL && strcmp(m, member) == 0 && iface != NULL &&
           strcmp(iface, SCREENCAST_IFACE) == 0 &&
           (path == NULL || strcmp(path, PORTAL_PATH) == 0) &&
           (dest == NULL || strcmp(dest, PORTAL_DEST) == 0);
}

/* ------------------------------------------------------------------ */
/* Start/SelectSources race                                          */
/* ------------------------------------------------------------------ */

static volatile int select_sources_pending = 0;

static DBusHandlerResult response_filter(DBusConnection *connection,
                                         DBusMessage    *message,
                                         void           *user_data)
{
    (void)connection;
    (void)user_data;

    if (message == NULL ||
        dbus_message_get_type(message) != DBUS_MESSAGE_TYPE_SIGNAL ||
        !dbus_message_is_signal(message, REQUEST_IFACE, RESPONSE_SIGNAL)) {
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    DBusMessageIter it;
    dbus_uint32_t code = 1;

    if (dbus_message_iter_init(message, &it) &&
        dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_UINT32) {
        dbus_message_iter_get_basic(&it, &code);
    }

    LOG("Request.Response code=%u\n", code);

    /* Success or cancellation both end the pending selection; WeMeet aborts
     * the share on cancellation, so there is no Start left to defer. */
    select_sources_pending = 0;

    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

static DBusConnection *filter_connection = NULL;

static void ensure_response_filter(DBusConnection *connection)
{
    if (connection == NULL || connection == filter_connection) {
        return;
    }

    if (dbus_connection_add_filter(connection, response_filter, NULL, NULL)) {
        filter_connection = connection;
        LOG("response filter installed\n");
    }
}

static void wait_for_select_sources(DBusConnection *connection)
{
    struct timespec step = {
        .tv_sec = 0,
        .tv_nsec = DISPATCH_STEP_MS * 1000L * 1000L,
    };

    int elapsed = 0;

    LOG("Start attempted, waiting for SelectSources response\n");

    while (select_sources_pending && elapsed < WAIT_TIMEOUT_MS) {
        dbus_connection_read_write_dispatch(connection, DISPATCH_STEP_MS);
        nanosleep(&step, NULL);
        elapsed += DISPATCH_STEP_MS;
    }

    if (select_sources_pending) {
        fprintf(stderr, "[wemeet-portal-fix] timeout waiting for "
                        "SelectSources response, forwarding Start anyway\n");
    } else {
        LOG("forwarding Start after sources selected\n");
    }

    select_sources_pending = 0;
}

/* ------------------------------------------------------------------ */
/* cursor_mode=embedded                                              */
/* ------------------------------------------------------------------ */

/* Append a {sv} entry built from one value of a supported basic type. */
static bool append_variant(DBusMessageIter *options,
                           const char      *key,
                           int              type,
                           const void      *value)
{
    const char *signature = NULL;

    switch (type) {
    case DBUS_TYPE_UINT32:
        signature = "u";
        break;
    case DBUS_TYPE_BOOLEAN:
        signature = "b";
        break;
    case DBUS_TYPE_STRING:
        signature = "s";
        break;
    case DBUS_TYPE_OBJECT_PATH:
        signature = "o";
        break;
    default:
        return false;
    }

    DBusMessageIter entry;
    DBusMessageIter variant;

    if (!dbus_message_iter_open_container(options, DBUS_TYPE_DICT_ENTRY,
                                          NULL, &entry)) {
        return false;
    }
    if (!dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key)) {
        return false;
    }
    if (!dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT,
                                          signature, &variant)) {
        return false;
    }
    if (!dbus_message_iter_append_basic(&variant, type, value)) {
        return false;
    }
    return dbus_message_iter_close_container(&entry, &variant) &&
           dbus_message_iter_close_container(options, &entry);
}

static bool copy_or_patch_option(DBusMessageIter *options,
                                 const char      *key,
                                 DBusMessageIter *variant_in,
                                 bool            *saw_cursor_mode)
{
    if (strcmp(key, "cursor_mode") == 0) {
        dbus_uint32_t mode = CURSOR_EMBEDDED;
        *saw_cursor_mode = true;
        LOG("SelectSources: overriding cursor_mode with %u\n", mode);
        return append_variant(options, key, DBUS_TYPE_UINT32, &mode);
    }

    DBusMessageIter inner;
    dbus_message_iter_recurse(variant_in, &inner);
    int type = dbus_message_iter_get_arg_type(&inner);

    switch (type) {
    case DBUS_TYPE_UINT32: {
        dbus_uint32_t value = 0;
        dbus_message_iter_get_basic(&inner, &value);
        return append_variant(options, key, type, &value);
    }
    case DBUS_TYPE_BOOLEAN: {
        dbus_bool_t value = FALSE;
        dbus_message_iter_get_basic(&inner, &value);
        return append_variant(options, key, type, &value);
    }
    case DBUS_TYPE_STRING: {
        const char *value = NULL;
        dbus_message_iter_get_basic(&inner, &value);
        return append_variant(options, key, type, &value);
    }
    case DBUS_TYPE_OBJECT_PATH: {
        const char *value = NULL;
        dbus_message_iter_get_basic(&inner, &value);
        return append_variant(options, key, type, &value);
    }
    default:
        /* Unsupported option type: leave the message untouched. */
        return false;
    }
}

static DBusMessage *patch_select_sources(DBusMessage *message)
{
    if (!is_portal_method_call(message, SELECT_SOURCES)) {
        return message;
    }

    DBusMessageIter in;

    if (!dbus_message_iter_init(message, &in) ||
        dbus_message_iter_get_arg_type(&in) != DBUS_TYPE_OBJECT_PATH) {
        return message;
    }

    const char *session_handle = NULL;
    dbus_message_iter_get_basic(&in, &session_handle);

    if (!dbus_message_iter_next(&in) ||
        dbus_message_iter_get_arg_type(&in) != DBUS_TYPE_ARRAY) {
        return message;
    }

    DBusMessage *patched = dbus_message_new_method_call(
        dbus_message_get_destination(message), dbus_message_get_path(message),
        dbus_message_get_interface(message), dbus_message_get_member(message));

    if (patched == NULL) {
        return message;
    }

    dbus_message_set_auto_start(patched,
                                dbus_message_get_auto_start(message));
    dbus_message_set_no_reply(patched, dbus_message_get_no_reply(message));

    DBusMessageIter out;
    DBusMessageIter options;
    DBusMessageIter options_in;

    dbus_message_iter_init_append(patched, &out);
    if (!dbus_message_iter_append_basic(&out, DBUS_TYPE_OBJECT_PATH,
                                        &session_handle) ||
        !dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "{sv}",
                                          &options)) {
        dbus_message_unref(patched);
        return message;
    }

    dbus_message_iter_recurse(&in, &options_in);

    bool saw_cursor_mode = false;

    while (dbus_message_iter_get_arg_type(&options_in) != DBUS_TYPE_INVALID) {
        if (dbus_message_iter_get_arg_type(&options_in) != DBUS_TYPE_DICT_ENTRY) {
            dbus_message_unref(patched);
            return message;
        }

        DBusMessageIter entry;
        dbus_message_iter_recurse(&options_in, &entry);

        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_STRING) {
            dbus_message_unref(patched);
            return message;
        }

        const char *key = NULL;
        dbus_message_iter_get_basic(&entry, &key);

        if (!dbus_message_iter_next(&entry) ||
            dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_VARIANT ||
            !copy_or_patch_option(&options, key, &entry, &saw_cursor_mode)) {
            dbus_message_unref(patched);
            return message;
        }

        dbus_message_iter_next(&options_in);
    }

    if (!saw_cursor_mode) {
        dbus_uint32_t mode = CURSOR_EMBEDDED;
        LOG("SelectSources: adding cursor_mode = %u\n", mode);
        if (!append_variant(&options, "cursor_mode", DBUS_TYPE_UINT32, &mode)) {
            dbus_message_unref(patched);
            return message;
        }
    }

    if (!dbus_message_iter_close_container(&out, &options)) {
        dbus_message_unref(patched);
        return message;
    }

    return patched;
}

static void unref_if_patched(DBusMessage *patched, DBusMessage *original)
{
    if (patched != NULL && patched != original) {
        dbus_message_unref(patched);
    }
}

/* Shared pre-send work for every intercepted entry point. */
static void prepare_message(DBusConnection *connection, DBusMessage *message)
{
    if (debug_enabled()) {
        LOG("send type=%d iface=%s member=%s dest=%s connected=%d\n",
            dbus_message_get_type(message),
            dbus_message_get_interface(message) ?: "(null)",
            dbus_message_get_member(message) ?: "(null)",
            dbus_message_get_destination(message) ?: "(null)",
            dbus_connection_get_is_connected(connection));
    }

    ensure_response_filter(connection);

    if (is_portal_method_call(message, SELECT_SOURCES)) {
        select_sources_pending = 1;
        LOG("SelectSources sent, marking pending\n");
    } else if (is_portal_method_call(message, START_METHOD) &&
               select_sources_pending) {
        wait_for_select_sources(connection);
    }
}

typedef dbus_bool_t (*send_with_reply_t)(DBusConnection   *connection,
                                         DBusMessage      *message,
                                         DBusPendingCall **pending_return,
                                         int               timeout_milliseconds);

dbus_bool_t dbus_connection_send_with_reply(DBusConnection   *connection,
                                            DBusMessage      *message,
                                            DBusPendingCall **pending_return,
                                            int               timeout_milliseconds)
{
    static send_with_reply_t real_func;

    if (real_func == NULL) {
        real_func =
            (send_with_reply_t)must_dlsym("dbus_connection_send_with_reply");
    }

    prepare_message(connection, message);
    DBusMessage *patched = patch_select_sources(message);
    dbus_bool_t ret =
        real_func(connection, patched, pending_return, timeout_milliseconds);
    unref_if_patched(patched, message);

    return ret;
}

static void log_reply(DBusMessage *reply)
{
    if (!debug_enabled()) {
        return;
    }

    if (reply == NULL) {
        LOG("block call returned NULL\n");
        return;
    }

    if (dbus_message_get_type(reply) == DBUS_MESSAGE_TYPE_ERROR) {
        DBusMessageIter it;
        const char *text = "(no text)";
        if (dbus_message_iter_init(reply, &it) &&
            dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_STRING) {
            dbus_message_iter_get_basic(&it, &text);
        }
        LOG("block call error %s: %s\n",
            dbus_message_get_error_name(reply) ?: "(null)", text);
        return;
    }

    if (dbus_message_get_type(reply) == DBUS_MESSAGE_TYPE_METHOD_RETURN) {
        DBusMessageIter it;
        if (dbus_message_iter_init(reply, &it) &&
            dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_STRING) {
            const char *text = NULL;
            dbus_message_iter_get_basic(&it, &text);
            LOG("block call return string: %s\n", text ?: "(null)");
        } else {
            LOG("block call returned non-string\n");
        }
    }
}

typedef DBusMessage *(*send_with_reply_and_block_t)(DBusConnection *connection,
                                                    DBusMessage    *message,
                                                    int             timeout,
                                                    DBusError      *error);

DBusMessage *
dbus_connection_send_with_reply_and_block(DBusConnection *connection,
                                          DBusMessage    *message,
                                          int             timeout_milliseconds,
                                          DBusError      *error)
{
    static send_with_reply_and_block_t real_func;

    if (real_func == NULL) {
        real_func = (send_with_reply_and_block_t)must_dlsym(
            "dbus_connection_send_with_reply_and_block");
    }

    prepare_message(connection, message);
    DBusMessage *patched = patch_select_sources(message);
    DBusMessage *ret =
        real_func(connection, patched, timeout_milliseconds, error);
    unref_if_patched(patched, message);

    return ret;
}

typedef dbus_bool_t (*send_t)(DBusConnection *connection,
                              DBusMessage    *message,
                              dbus_uint32_t  *client_serial);

dbus_bool_t dbus_connection_send(DBusConnection *connection,
                                 DBusMessage    *message,
                                 dbus_uint32_t  *client_serial)
{
    static send_t real_func;

    if (real_func == NULL) {
        real_func = (send_t)must_dlsym("dbus_connection_send");
    }

    prepare_message(connection, message);
    DBusMessage *patched = patch_select_sources(message);
    dbus_bool_t ret = real_func(connection, patched, client_serial);
    unref_if_patched(patched, message);

    return ret;
}

typedef void (*send_preallocated_t)(DBusConnection       *connection,
                                    DBusPreallocatedSend *preallocated,
                                    DBusMessage          *message,
                                    dbus_uint32_t        *client_serial);

void dbus_connection_send_preallocated(DBusConnection       *connection,
                                       DBusPreallocatedSend *preallocated,
                                       DBusMessage          *message,
                                       dbus_uint32_t        *client_serial)
{
    static send_preallocated_t real_func;

    if (real_func == NULL) {
        real_func =
            (send_preallocated_t)must_dlsym("dbus_connection_send_preallocated");
    }

    prepare_message(connection, message);
    DBusMessage *patched = patch_select_sources(message);
    real_func(connection, preallocated, patched, client_serial);
    unref_if_patched(patched, message);
}

__attribute__((constructor)) static void portal_fix_init(void)
{
    LOG("loaded portal fix (cursor_mode + Start deferral), debug=%d\n",
        debug_enabled());
}
