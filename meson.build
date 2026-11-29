project('vsysinfo', ['cpp'],
  version: '0.1.0',
  meson_version: '>= 0.62.0',
  default_options: [
    'warning_level=2',
    'werror=false',
    'cpp_std=c++20',
  ],
)

cpp = meson.get_compiler('cpp')

enki_dep = dependency('enki', required: true)
threads_dep = dependency('threads', required: true)
dbus_dep = dependency('dbus-1', required: false)
m_dep = cpp.find_library('m', required: false)

vsysinfo_deps = [
  enki_dep,
  threads_dep,
]
vsysinfo_args = ['-Wno-missing-field-initializers']

if dbus_dep.found()
  vsysinfo_deps += dbus_dep
  vsysinfo_args += ['-DVSYSINFO_HAS_DBUS=1']
endif

if m_dep.found()
  vsysinfo_deps += m_dep
endif

vsysinfo_src = files(
  'src/main.cpp',
  'src/core/sysinfo_engine.cpp',
  'src/core/global_menu_exporter.cpp',
  'src/ui/vsysinfo_app.cpp',
)

vsysinfo_inc = [
  include_directories('src', 'src/core', 'src/ui'),
]

executable('vsysinfo',
  vsysinfo_src,
  include_directories: vsysinfo_inc,
  dependencies: vsysinfo_deps,
  cpp_args: vsysinfo_args,
  install: true,
)

# Desktop launcher
install_data('vsysinfo.desktop',
  install_dir: get_option('datadir') / 'applications'
)

# Application Icon
install_data('vsysinfo.png',
  install_dir: get_option('datadir') / 'icons' / 'hicolor' / '256x256' / 'apps'
)

# Logo asset
install_data('logo.png',
  install_dir: get_option('datadir') / 'vsysinfo'
)
