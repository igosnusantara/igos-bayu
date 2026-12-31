# The status bar without its views: the tray (StatusNotifierWatcher and its
# items), a dbusmenu client, the AppMenu registrar and the application menu,
# media players, battery, Wi-Fi, brightness and power glue, the clock's format
# and org.bayu.Statusbar.
add_library(bayu-shell-statusbar STATIC
    app_menu_registrar.cpp
    app_menu_registrar.h
    application_menu.cpp
    application_menu.h
    battery.cpp
    battery.h
    brightness.cpp
    brightness.h
    caffeine.cpp
    caffeine.h
    clipboard.cpp
    clipboard.h
    clock_format.cpp
    clock_format.h
    dbus_menu.cpp
    dbus_menu.h
    mpris.cpp
    mpris.h
    network_speed.cpp
    network_speed.h
    network_speed_popover.cpp
    network_speed_popover.h
    panel_config.cpp
    panel_config.h
    power_actions.cpp
    power_actions.h
    status_bar.cpp
    status_bar.h
    status_notifier_item.cpp
    status_notifier_item.h
    status_notifier_watcher.cpp
    status_notifier_watcher.h
    system_stats.cpp
    system_stats.h
    system_stats_popover.cpp
    system_stats_popover.h
    system_tray_model.cpp
    system_tray_model.h
    vpn_notifier.cpp
    vpn_notifier.h
    wireless_status.cpp
    wireless_status.h
)
target_link_libraries(bayu-shell-statusbar PUBLIC bayu-shell-common Bayu::UPowerClient
    Bayu::PowerProfilesClient Bayu::NetworkManagerClient)
