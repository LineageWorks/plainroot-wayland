project(
  'plainroot-wayland',
  ['c', 'cpp'],
  version: '0.14.0',
  license: 'LGPL-3.0-or-later',
  license_files: ['LICENSE', 'COPYING'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
    'default_library=shared',
  ],
)

fs = import('fs')

wayland_dep = dependency('wayland-client', version: '>= 1.22')
wayland_cursor_dep = dependency('wayland-cursor', version: '>= 1.22')
xkbcommon_dep = dependency('xkbcommon', version: '>= 1.0')
wayland_protocols_dep = dependency('wayland-protocols', version: '>= 1.31')
threads_dep = dependency('threads')
wayland_scanner = find_program('wayland-scanner')

xdg_shell_xml = files(
  wayland_protocols_dep.get_variable('pkgdatadir') /
  'stable/xdg-shell/xdg-shell.xml',
)
xdg_shell_header = custom_target(
  'xdg-shell-client-header',
  input: xdg_shell_xml,
  output: 'xdg-shell-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
xdg_shell_code = custom_target(
  'xdg-shell-private-code',
  input: xdg_shell_xml,
  output: 'xdg-shell-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

xdg_foreign_xml = files(
  wayland_protocols_dep.get_variable('pkgdatadir') /
  'unstable/xdg-foreign/xdg-foreign-unstable-v2.xml',
)
xdg_foreign_header = custom_target(
  'xdg-foreign-client-header',
  input: xdg_foreign_xml,
  output: 'xdg-foreign-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
xdg_foreign_code = custom_target(
  'xdg-foreign-private-code',
  input: xdg_foreign_xml,
  output: 'xdg-foreign-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

presentation_time_xml = files(
  wayland_protocols_dep.get_variable('pkgdatadir') /
  'stable/presentation-time/presentation-time.xml',
)
presentation_time_header = custom_target(
  'presentation-time-client-header',
  input: presentation_time_xml,
  output: 'presentation-time-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
presentation_time_code = custom_target(
  'presentation-time-private-code',
  input: presentation_time_xml,
  output: 'presentation-time-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

activation_xml = files(
  wayland_protocols_dep.get_variable('pkgdatadir') /
  'staging/xdg-activation/xdg-activation-v1.xml',
)
activation_header = custom_target(
  'xdg-activation-client-header',
  input: activation_xml,
  output: 'xdg-activation-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
activation_code = custom_target(
  'xdg-activation-private-code',
  input: activation_xml,
  output: 'xdg-activation-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

text_input_xml = files(wayland_protocols_dep.get_variable('pkgdatadir') /
  'unstable/text-input/text-input-unstable-v3.xml')
text_input_header = custom_target('text-input-client-header', input: text_input_xml,
  output: 'text-input-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
text_input_code = custom_target('text-input-private-code', input: text_input_xml,
  output: 'text-input-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

gestures_xml = files(wayland_protocols_dep.get_variable('pkgdatadir') /
  'unstable/pointer-gestures/pointer-gestures-unstable-v1.xml')
gestures_header = custom_target('pointer-gestures-client-header', input: gestures_xml,
  output: 'pointer-gestures-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
gestures_code = custom_target('pointer-gestures-private-code', input: gestures_xml,
  output: 'pointer-gestures-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

fractional_scale_xml = files(wayland_protocols_dep.get_variable('pkgdatadir') /
  'staging/fractional-scale/fractional-scale-v1.xml')
fractional_scale_header = custom_target('fractional-scale-client-header', input: fractional_scale_xml,
  output: 'fractional-scale-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
fractional_scale_code = custom_target('fractional-scale-private-code', input: fractional_scale_xml,
  output: 'fractional-scale-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

viewporter_xml = files(wayland_protocols_dep.get_variable('pkgdatadir') /
  'stable/viewporter/viewporter.xml')
viewporter_header = custom_target('viewporter-client-header', input: viewporter_xml,
  output: 'viewporter-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
viewporter_code = custom_target('viewporter-private-code', input: viewporter_xml,
  output: 'viewporter-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

xdg_output_xml = files(wayland_protocols_dep.get_variable('pkgdatadir') /
  'unstable/xdg-output/xdg-output-unstable-v1.xml')
xdg_output_header = custom_target('xdg-output-client-header', input: xdg_output_xml,
  output: 'xdg-output-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
xdg_output_code = custom_target('xdg-output-private-code', input: xdg_output_xml,
  output: 'xdg-output-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

wayland_protocol_sources = [
  xdg_output_header,
  xdg_output_code,
  fractional_scale_header,
  fractional_scale_code,
  viewporter_header,
  viewporter_code,
  gestures_header,
  gestures_code,
  text_input_header,
  text_input_code,
  xdg_shell_header,
  xdg_shell_code,
  xdg_foreign_header,
  xdg_foreign_code,
  presentation_time_header,
  presentation_time_code,
  activation_header,
  activation_code,
]
wayland_cpp_args = ['-DPLAINROOT_WAYLAND_BUILD', '-fvisibility-inlines-hidden']
xdg_dialog_xml_path = join_paths(
  wayland_protocols_dep.get_variable('pkgdatadir'),
  'staging/xdg-dialog/xdg-dialog-v1.xml',
)
if fs.exists(xdg_dialog_xml_path)
  xdg_dialog_xml = files(xdg_dialog_xml_path)
  xdg_dialog_header = custom_target(
    'xdg-dialog-client-header',
    input: xdg_dialog_xml,
    output: 'xdg-dialog-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  xdg_dialog_code = custom_target(
    'xdg-dialog-private-code',
    input: xdg_dialog_xml,
    output: 'xdg-dialog-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )
  wayland_protocol_sources += [xdg_dialog_header, xdg_dialog_code]
  wayland_cpp_args += ['-DPLAINROOT_WAYLAND_HAS_XDG_DIALOG']
endif

layer_shell_xml = files('protocols/wlr-layer-shell-unstable-v1.xml')
layer_shell_header = custom_target(
  'wlr-layer-shell-client-header',
  input: layer_shell_xml,
  output: 'wlr-layer-shell-client-protocol.h',
  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
layer_shell_code = custom_target(
  'wlr-layer-shell-private-code',
  input: layer_shell_xml,
  output: 'wlr-layer-shell-protocol.c',
  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

wayland_library = library(
  'plainroot-wayland',
  [
    'src/activation.cpp',
    'src/display.cpp',
    'src/events.cpp',
    'src/fractional_scale.cpp',
    'src/input.cpp',
    'src/text_input.cpp',
    'src/input_keyboard.cpp',
    'src/input_pointer.cpp',
    'src/pointer_gestures.cpp',
    'src/clipboard.cpp',
    'src/output.cpp',
    'src/window.cpp',
    'src/window_events.cpp',
    'src/layer_surface.cpp',
    'src/layer_popup.cpp',
    wayland_protocol_sources,
    layer_shell_header,
    layer_shell_code,
  ],
  dependencies: [wayland_dep, wayland_cursor_dep, xkbcommon_dep, threads_dep],
  include_directories: include_directories('include', '.'),
  cpp_args: wayland_cpp_args,
  c_args: ['-fvisibility=hidden'],
  version: meson.project_version(),
  soversion: '0',
  gnu_symbol_visibility: 'hidden',
  link_args: ['-Wl,--version-script=' +
    (meson.current_source_dir() / 'plainroot-wayland.map')],
  link_depends: files('plainroot-wayland.map'),
  install: true,
)

install_headers(
  'include/plainroot/wayland/wayland.h',
  subdir: 'plainroot/wayland',
)

pkg = import('pkgconfig')
pkg.generate(
  wayland_library,
  name: 'plainroot-wayland',
  description: 'Compositor-neutral Wayland client, outputs, windows, and input',
  version: meson.project_version(),
  subdirs: '.',
  requires_private: [
    'wayland-client >= 1.22',
    'wayland-cursor >= 1.22',
    'xkbcommon >= 1.0',
  ],
)

if get_option('build_probe')
  executable(
    'plainroot-wayland-probe',
    'examples/probe.c',
    link_with: wayland_library,
    include_directories: include_directories('include'),
    install: false,
  )
  executable(
    'plainroot-wayland-parent-lifecycle-probe',
    'examples/parent_lifecycle_probe.cpp',
    link_with: wayland_library,
    include_directories: include_directories('include'),
    dependencies: [wayland_dep],
    install: false,
  )
endif

suspension_test = executable('plainroot-wayland-window-suspension-test',
  ['tests/window_suspension.cpp', text_input_header, xdg_shell_header,
   xdg_foreign_header, activation_header, presentation_time_header, layer_shell_header],
  objects: wayland_library.extract_all_objects(recursive: true),
  include_directories: include_directories('include', 'src', '.'),
  dependencies: [wayland_dep, wayland_cursor_dep, xkbcommon_dep, threads_dep],
  cpp_args: wayland_cpp_args, build_by_default: get_option('build_tests'))
clipboard_mime_test = executable('plainroot-wayland-clipboard-mime-test',
  'tests/clipboard_mime.cpp', include_directories: include_directories('src'),
  build_by_default: get_option('build_tests'))
test('Clipboard URI and text MIME selection', clipboard_mime_test)

test('Wayland toplevel suspend and resume', suspension_test)

keyboard_repeat_test = executable('plainroot-wayland-keyboard-repeat-test',
  ['tests/keyboard_repeat.cpp', text_input_header, xdg_shell_header,
   xdg_foreign_header, activation_header, presentation_time_header, layer_shell_header],
  objects: wayland_library.extract_all_objects(recursive: true),
  include_directories: include_directories('include', 'src', '.'),
  dependencies: [wayland_dep, wayland_cursor_dep, xkbcommon_dep, threads_dep],
  cpp_args: wayland_cpp_args, build_by_default: get_option('build_tests'))
test('Wayland live keyboard repeat state', keyboard_repeat_test)

server_dep = dependency('wayland-server', required: get_option('build_tests'))
if server_dep.found()
  xdg_output_server_header = custom_target('xdg-output-server-header', input: xdg_output_xml,
    output: 'xdg-output-server-protocol.h',
    command: [wayland_scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
  output_geometry_test = executable('plainroot-wayland-output-geometry-test',
    ['tests/output_geometry.cpp', xdg_output_server_header, text_input_header, xdg_shell_header,
     xdg_foreign_header, activation_header, presentation_time_header, layer_shell_header],
    objects: wayland_library.extract_all_objects(recursive: true),
    include_directories: include_directories('include', 'src', '.'),
    dependencies: [wayland_dep, wayland_cursor_dep, xkbcommon_dep, threads_dep, server_dep],
    cpp_args: wayland_cpp_args, build_by_default: get_option('build_tests'))
  test('Wayland logical output geometry and integer fallback', output_geometry_test, timeout: 10)

  gestures_server_header = custom_target('pointer-gestures-server-header', input: gestures_xml,
    output: 'pointer-gestures-server-protocol.h',
    command: [wayland_scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
  gestures_test = executable('plainroot-wayland-pointer-gestures-test',
    ['tests/pointer_gestures.cpp', gestures_server_header, text_input_header, xdg_shell_header,
     xdg_foreign_header, activation_header, presentation_time_header, layer_shell_header],
    objects: wayland_library.extract_all_objects(recursive: true),
    include_directories: include_directories('include', 'src', '.'),
    dependencies: [wayland_dep, wayland_cursor_dep, xkbcommon_dep, threads_dep, server_dep],
    cpp_args: wayland_cpp_args, build_by_default: get_option('build_tests'))
  test('Wayland swipe and pinch protocol', gestures_test, timeout: 10)
  transient_server_header = custom_target('transient-xdg-shell-server-header', input: xdg_shell_xml,
    output: 'xdg-shell-server-protocol.h', command: [wayland_scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
  transient_test = executable('plainroot-wayland-local-transient-test',
    ['tests/local_transient.cpp', transient_server_header, text_input_header, xdg_shell_header,
     xdg_foreign_header, activation_header, presentation_time_header, layer_shell_header],
    objects: wayland_library.extract_all_objects(recursive: true),
    include_directories: include_directories('include', 'src', '.'),
    dependencies: [wayland_dep, wayland_cursor_dep, xkbcommon_dep, threads_dep, server_dep],
    cpp_args: wayland_cpp_args, build_by_default: get_option('build_tests'))
  test('Local transient parent before mapping without xdg-dialog', transient_test)
  text_input_server_header = custom_target('text-input-server-header', input: text_input_xml,
    output: 'text-input-server-protocol.h',
    command: [wayland_scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
  text_input_test = executable('plainroot-wayland-text-input-test',
    ['tests/text_input.cpp', text_input_server_header, text_input_header, xdg_shell_header,
     xdg_foreign_header, activation_header, presentation_time_header, layer_shell_header],
    objects: wayland_library.extract_all_objects(recursive: true),
    include_directories: include_directories('include', 'src', '.'),
    dependencies: [wayland_dep, wayland_cursor_dep, xkbcommon_dep, threads_dep, server_dep],
    cpp_args: wayland_cpp_args, build_by_default: get_option('build_tests'))
  test('Wayland text-input-v3 protocol', text_input_test)
endif
