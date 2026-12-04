# Qt6 GUI. No class uses Q_OBJECT (only lambdas are connected to Qt's own
# signals), so the Qt meta-object compiler (moc) is not needed.
qt6_dep = dependency('qt6', modules : ['Widgets', 'DBus'])

gui_sources = files(
  'main.cpp',
  'main_window.cpp',
  'theme.cpp',
  'tracker_client.cpp',
  'widgets.cpp',
  'process_actions.cpp',
  'overview_tab.cpp',
  'apps_tab.cpp',
  'processes_tab.cpp',
  'battery_tab.cpp',
  'settings_tab.cpp',
  'notifier.cpp',
  'csv_export.cpp',
)

executable('power-tracker-gui',
  gui_sources,
  include_directories : inc_common,
  dependencies : [qt6_dep],
  install : true
)
