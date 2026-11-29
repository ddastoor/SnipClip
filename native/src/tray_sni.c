#define _POSIX_C_SOURCE 200809L

#include "tray_sni.h"

#include <gio/gio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SNI_WATCHER_NAME "org.kde.StatusNotifierWatcher"
#define SNI_WATCHER_PATH "/StatusNotifierWatcher"
#define SNI_WATCHER_IFACE "org.kde.StatusNotifierWatcher"
#define SNI_ITEM_PATH "/StatusNotifierItem"
#define SNI_MENU_PATH "/MenuBar"

static const gchar SNI_INTROSPECTION_XML[] =
    "<node>"
    "  <interface name='org.kde.StatusNotifierItem'>"
    "    <property name='Category' type='s' access='read'/>"
    "    <property name='Id' type='s' access='read'/>"
    "    <property name='Title' type='s' access='read'/>"
    "    <property name='Status' type='s' access='read'/>"
    "    <property name='IconName' type='s' access='read'/>"
    "    <property name='ItemIsMenu' type='b' access='read'/>"
    "    <property name='Menu' type='o' access='read'/>"
    "    <method name='ContextMenu'>"
    "      <arg name='x' type='i' direction='in'/>"
    "      <arg name='y' type='i' direction='in'/>"
    "    </method>"
    "    <method name='Activate'>"
    "      <arg name='x' type='i' direction='in'/>"
    "      <arg name='y' type='i' direction='in'/>"
    "    </method>"
    "    <method name='SecondaryActivate'>"
    "      <arg name='x' type='i' direction='in'/>"
    "      <arg name='y' type='i' direction='in'/>"
    "    </method>"
    "  </interface>"
    "</node>";

static const gchar DBUSMENU_INTROSPECTION_XML[] =
    "<node>"
    "  <interface name='com.canonical.dbusmenu'>"
    "    <property name='Version' type='u' access='read'/>"
    "    <property name='TextDirection' type='s' access='read'/>"
    "    <property name='Status' type='s' access='read'/>"
    "    <method name='GetLayout'>"
    "      <arg name='parentId' type='i' direction='in'/>"
    "      <arg name='recursionDepth' type='i' direction='in'/>"
    "      <arg name='propertyNames' type='as' direction='in'/>"
    "      <arg name='revision' type='u' direction='out'/>"
    "      <arg name='layout' type='(ia{sv}av)' direction='out'/>"
    "    </method>"
    "    <method name='Event'>"
    "      <arg name='id' type='i' direction='in'/>"
    "      <arg name='eventId' type='s' direction='in'/>"
    "      <arg name='data' type='v' direction='in'/>"
    "      <arg name='timestamp' type='u' direction='in'/>"
    "    </method>"
    "    <method name='AboutToShow'>"
    "      <arg name='id' type='i' direction='in'/>"
    "      <arg name='needUpdate' type='b' direction='out'/>"
    "    </method>"
    "  </interface>"
    "</node>";

typedef struct {
    ScTraySni *tray;
    gint refs;
} TrayBox;

struct ScTraySni {
    ScTrayCallbacks cbs;
    void *user_data;
    TrayBox *box;
    GCancellable *cancellable;
    GDBusConnection *bus;
    GDBusNodeInfo *sni_node;
    GDBusNodeInfo *menu_node;
    guint sni_reg_id;
    guint menu_reg_id;
    guint own_name_id;
    bool registered;
    char bus_name[128];
};

static TrayBox *tbox_ref(TrayBox *b) {
    g_atomic_int_inc(&b->refs);
    return b;
}

static void tbox_unref(gpointer p) {
    TrayBox *b = (TrayBox *)p;
    if (b && g_atomic_int_dec_and_test(&b->refs)) {
        g_free(b);
    }
}

static void dispatch_action(ScTraySni *tray, gint item_id) {
    if (!tray) return;
    if (item_id == 1 && tray->cbs.on_new_snip) {
        tray->cbs.on_new_snip(tray->user_data);
    } else if (item_id == 2 && tray->cbs.on_open_window) {
        tray->cbs.on_open_window(tray->user_data);
    } else if (item_id == 3 && tray->cbs.on_quit) {
        tray->cbs.on_quit(tray->user_data);
    }
}

static void sni_method_call(
    GDBusConnection *conn,
    const gchar *sender,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *method_name,
    GVariant *parameters,
    GDBusMethodInvocation *invocation,
    gpointer user_data
) {
    (void)conn;
    (void)sender;
    (void)object_path;
    (void)interface_name;
    (void)parameters;
    ScTraySni *tray = (ScTraySni *)user_data;
    if (g_strcmp0(method_name, "Activate") == 0) {
        dispatch_action(tray, 2);
    } else if (g_strcmp0(method_name, "SecondaryActivate") == 0) {
        dispatch_action(tray, 1);
    }
    g_dbus_method_invocation_return_value(invocation, NULL);
}

static GVariant *sni_get_property(
    GDBusConnection *conn,
    const gchar *sender,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *property_name,
    GError **error,
    gpointer user_data
) {
    (void)conn;
    (void)sender;
    (void)object_path;
    (void)interface_name;
    (void)error;
    (void)user_data;

    if (g_strcmp0(property_name, "Category") == 0) return g_variant_new_string("ApplicationStatus");
    if (g_strcmp0(property_name, "Id") == 0) return g_variant_new_string("snipclip");
    if (g_strcmp0(property_name, "Title") == 0) return g_variant_new_string("SnipClip");
    if (g_strcmp0(property_name, "Status") == 0) return g_variant_new_string("Active");
    if (g_strcmp0(property_name, "IconName") == 0) return g_variant_new_string("snipclip");
    if (g_strcmp0(property_name, "ItemIsMenu") == 0) return g_variant_new_boolean(FALSE);
    if (g_strcmp0(property_name, "Menu") == 0) return g_variant_new_object_path(SNI_MENU_PATH);
    return NULL;
}

static GVariant *build_menu_item_variant(gint id, const char *label) {
    GVariantBuilder props;
    g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&props, "{sv}", "label", g_variant_new_string(label));
    g_variant_builder_add(&props, "{sv}", "enabled", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&props, "{sv}", "visible", g_variant_new_boolean(TRUE));

    GVariantBuilder empty_children;
    g_variant_builder_init(&empty_children, G_VARIANT_TYPE("av"));
    return g_variant_new("(ia{sv}av)", id, &props, &empty_children);
}

static void menu_method_call(
    GDBusConnection *conn,
    const gchar *sender,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *method_name,
    GVariant *parameters,
    GDBusMethodInvocation *invocation,
    gpointer user_data
) {
    (void)conn;
    (void)sender;
    (void)object_path;
    (void)interface_name;
    ScTraySni *tray = (ScTraySni *)user_data;

    if (g_strcmp0(method_name, "GetLayout") == 0) {
        GVariantBuilder root_props;
        g_variant_builder_init(&root_props, G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&root_props, "{sv}", "children-display", g_variant_new_string("submenu"));

        GVariantBuilder children;
        g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
        g_variant_builder_add(&children, "v", build_menu_item_variant(1, "New Snip"));
        g_variant_builder_add(&children, "v", build_menu_item_variant(2, "Open Window"));
        g_variant_builder_add(&children, "v", build_menu_item_variant(3, "Quit SnipClip"));

        g_dbus_method_invocation_return_value(
            invocation,
            g_variant_new("(u(ia{sv}av))", 1u, 0, &root_props, &children)
        );
        return;
    }

    if (g_strcmp0(method_name, "Event") == 0) {
        gint id = 0;
        const gchar *event_id = NULL;
        GVariant *data = NULL;
        guint32 ts = 0;
        g_variant_get(parameters, "(i&svu)", &id, &event_id, &data, &ts);
        if (data) g_variant_unref(data);
        if (g_strcmp0(event_id, "clicked") == 0) {
            dispatch_action(tray, id);
        }
        g_dbus_method_invocation_return_value(invocation, NULL);
        return;
    }

    if (g_strcmp0(method_name, "AboutToShow") == 0) {
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", FALSE));
        return;
    }

    g_dbus_method_invocation_return_value(invocation, NULL);
}

static GVariant *menu_get_property(
    GDBusConnection *conn,
    const gchar *sender,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *property_name,
    GError **error,
    gpointer user_data
) {
    (void)conn;
    (void)sender;
    (void)object_path;
    (void)interface_name;
    (void)error;
    (void)user_data;

    if (g_strcmp0(property_name, "Version") == 0) return g_variant_new_uint32(3u);
    if (g_strcmp0(property_name, "TextDirection") == 0) return g_variant_new_string("ltr");
    if (g_strcmp0(property_name, "Status") == 0) return g_variant_new_string("normal");
    return NULL;
}

static const GDBusInterfaceVTable k_sni_vtable = {
    sni_method_call,
    sni_get_property,
    NULL,
    { 0 }
};

static const GDBusInterfaceVTable k_menu_vtable = {
    menu_method_call,
    menu_get_property,
    NULL,
    { 0 }
};

static void on_watcher_register_done(GObject *source, GAsyncResult *res, gpointer user_data) {
    TrayBox *box = (TrayBox *)user_data;
    GError *err = NULL;
    GVariant *ret = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), res, &err);
    if (ret) {
        g_variant_unref(ret);
        if (box->tray) {
            box->tray->registered = true;
        }
    }
    if (err) {
        g_error_free(err);
    }
    tbox_unref(box);
}

static void on_bus_ready(GObject *source, GAsyncResult *res, gpointer user_data) {
    (void)source;
    TrayBox *box = (TrayBox *)user_data;
    GError *err = NULL;
    GDBusConnection *bus = g_bus_get_finish(res, &err);
    ScTraySni *tray = box->tray;
    if (!tray || !bus) {
        if (bus) g_object_unref(bus);
        if (err) g_error_free(err);
        tbox_unref(box);
        return;
    }

    tray->bus = bus;
    tray->sni_node = g_dbus_node_info_new_for_xml(SNI_INTROSPECTION_XML, NULL);
    tray->menu_node = g_dbus_node_info_new_for_xml(DBUSMENU_INTROSPECTION_XML, NULL);

    if (tray->sni_node && tray->sni_node->interfaces && tray->sni_node->interfaces[0]) {
        tray->sni_reg_id = g_dbus_connection_register_object(
            bus,
            SNI_ITEM_PATH,
            tray->sni_node->interfaces[0],
            &k_sni_vtable,
            tray,
            NULL,
            NULL
        );
    }
    if (tray->menu_node && tray->menu_node->interfaces && tray->menu_node->interfaces[0]) {
        tray->menu_reg_id = g_dbus_connection_register_object(
            bus,
            SNI_MENU_PATH,
            tray->menu_node->interfaces[0],
            &k_menu_vtable,
            tray,
            NULL,
            NULL
        );
    }

    tray->own_name_id = g_bus_own_name_on_connection(
        bus,
        tray->bus_name,
        G_BUS_NAME_OWNER_FLAGS_NONE,
        NULL,
        NULL,
        NULL,
        NULL
    );

    g_dbus_connection_call(
        bus,
        SNI_WATCHER_NAME,
        SNI_WATCHER_PATH,
        SNI_WATCHER_IFACE,
        "RegisterStatusNotifierItem",
        g_variant_new("(s)", tray->bus_name),
        NULL,
        G_DBUS_CALL_FLAGS_NO_AUTO_START,
        -1,
        tray->cancellable,
        on_watcher_register_done,
        tbox_ref(tray->box)
    );

    tbox_unref(box);
}

ScTraySni *sc_tray_sni_new(const ScTrayCallbacks *cbs, void *user_data) {
    ScTraySni *tray = (ScTraySni *)calloc(1, sizeof(ScTraySni));
    if (!tray) return NULL;
    if (cbs) {
        tray->cbs = *cbs;
    }
    tray->user_data = user_data;
    tray->box = g_new0(TrayBox, 1);
    tray->box->tray = tray;
    tray->box->refs = 1;
    tray->cancellable = g_cancellable_new();
    snprintf(tray->bus_name, sizeof(tray->bus_name), "org.kde.StatusNotifierItem-%ld-1", (long)getpid());

    g_bus_get(G_BUS_TYPE_SESSION, tray->cancellable, on_bus_ready, tbox_ref(tray->box));
    return tray;
}

bool sc_tray_sni_is_registered(const ScTraySni *tray) {
    return tray && tray->registered;
}

void sc_tray_sni_free(ScTraySni *tray) {
    if (!tray) return;
    g_cancellable_cancel(tray->cancellable);

    if (tray->own_name_id != 0) {
        g_bus_unown_name(tray->own_name_id);
        tray->own_name_id = 0;
    }
    if (tray->bus) {
        if (tray->sni_reg_id != 0) {
            g_dbus_connection_unregister_object(tray->bus, tray->sni_reg_id);
            tray->sni_reg_id = 0;
        }
        if (tray->menu_reg_id != 0) {
            g_dbus_connection_unregister_object(tray->bus, tray->menu_reg_id);
            tray->menu_reg_id = 0;
        }
        g_object_unref(tray->bus);
        tray->bus = NULL;
    }
    if (tray->sni_node) {
        g_dbus_node_info_unref(tray->sni_node);
        tray->sni_node = NULL;
    }
    if (tray->menu_node) {
        g_dbus_node_info_unref(tray->menu_node);
        tray->menu_node = NULL;
    }
    g_object_unref(tray->cancellable);
    tray->box->tray = NULL;
    tbox_unref(tray->box);
    free(tray);
}
