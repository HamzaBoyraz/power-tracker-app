daemon_sources = files(
  'main.cpp',
  'power_source.cpp',
  'proc_reader.cpp',
  'power_estimator.cpp',
  'battery_monitor.cpp',
  'storage.cpp',
  'rollup_engine.cpp',
)

daemon_deps = [thread_dep]
if sqlite_dep.found()
  daemon_deps += sqlite_dep
endif
if systemd_dep.found()
  daemon_deps += systemd_dep
endif

executable('power-tracker-daemon',
  daemon_sources,
  include_directories : inc_common,
  dependencies : daemon_deps,
  install : true
)
