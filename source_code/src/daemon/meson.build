daemon_sources = files(
  'main.cpp',
  'power_source.cpp',
  'proc_reader.cpp',
  'power_estimator.cpp',
  'battery_monitor.cpp',
  'storage.cpp',
  'rollup_engine.cpp',
  'app_resolver.cpp',
  'usage_queries.cpp',
  'process_control.cpp',
  'policy_manager.cpp',
  'dbus_service.cpp',
)

executable('power-tracker-daemon',
  daemon_sources,
  include_directories : inc_common,
  dependencies : [thread_dep, sqlite_dep, systemd_dep],
  install : true
)
