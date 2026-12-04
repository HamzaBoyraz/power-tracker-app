# systemd service: @BINDIR@ is replaced with the real install path
# (e.g. /usr/bin) so ExecStart always points to the installed daemon
service_conf = configuration_data()
service_conf.set('BINDIR', get_option('prefix') / get_option('bindir'))

systemd_unit_dir = get_option('prefix') / 'lib' / 'systemd' / 'system'
configure_file(
  input : 'power-tracker-daemon.service.in',
  output : 'power-tracker-daemon.service',
  configuration : service_conf,
  install_dir : systemd_unit_dir
)

# D-Bus policy: who may own the name / call the daemon
install_data('org.pardus.PowerTracker.conf',
  install_dir : get_option('datadir') / 'dbus-1' / 'system.d'
)

# application menu entry and icon
if get_option('build_gui')
  install_data('pardus-powertracker.desktop',
    install_dir : get_option('datadir') / 'applications'
  )
  install_data('power-tracker.svg',
    install_dir : get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps'
  )
endif
