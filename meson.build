project('power-tracker-app', 'cpp',
  version : '0.1.0',
  meson_version : '>= 1.1.0',
  default_options : [
    'cpp_std=c++20',
    'warning_level=3',
    'buildtype=debugoptimized'
  ]
)

inc_common = include_directories('src/common')

# Daemon bağımlılıkları (SQLite ve systemd henüz koda eklenmediği için şimdilik opsiyonel)
thread_dep = dependency('threads')
sqlite_dep = dependency('sqlite3', required : false)
systemd_dep = dependency('libsystemd', required : false)

subdir('src/daemon')

if get_option('build_gui')
  subdir('src/gui')
endif
