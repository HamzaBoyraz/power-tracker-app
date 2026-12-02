project('power-tracker-app', 'cpp',
  version : '0.2.0',
  meson_version : '>= 1.1.0',
  default_options : [
    'cpp_std=c++20',
    'warning_level=3',
    'buildtype=debugoptimized',
    # system service: install under /usr so systemd and D-Bus find the files
    'prefix=/usr'
  ]
)

inc_common = include_directories('src/common')

thread_dep = dependency('threads')
sqlite_dep = dependency('sqlite3', required : true)
# sd-bus (D-Bus library of systemd) lives in libsystemd
systemd_dep = dependency('libsystemd', required : true)

subdir('src/daemon')

if get_option('build_gui')
  subdir('src/gui')
endif

subdir('data')
