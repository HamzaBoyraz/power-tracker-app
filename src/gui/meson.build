qt6 = import('qt6')
qt6_dep = dependency('qt6', modules : ['Widgets', 'DBus'])

gui_sources = files(
  'main.cpp',
)

executable('power-tracker-gui',
  gui_sources,
  include_directories : inc_common,
  dependencies : [qt6_dep],
  install : true
)
