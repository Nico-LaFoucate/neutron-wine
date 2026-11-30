# libmfx64-gen.dll: Neutron's Intel Quick Sync (oneVPL) runtime, a winelib DLL (ELF libmfx64-gen.dll.so) built with
# OUR Wine's winegcc, like amfrt64. Deployed as
#   <prefix>/drive_c/windows/system32/DriverStore/FileRepository/iigd_dch.inf_amd64/libmfx64-gen.dll
# with the DLL override libmfx64-gen=native: the folder win32u names in the Intel adapter's "DriverStorePathForVPL".
#
# The encoder behind it is amfrt64's VA-API backend (../amfrt64/vaenc.c), compiled here for Intel
# (-DVAENC_VENDOR_ID=0x8086). It dlopen()s libva.so.2 / libva-drm.so.2 at run time: headers needed, no link.
# The oneVPL API headers (vpl/mfx*.h, MIT; Arch: libvpl, Fedora: libvpl-devel, Debian: libvpl-dev) are needed
# to build; -Dvpl_headers=<dir holding vpl/> when they are not in the default include path.
#
#   PATH=<our wine tree>/bin:$PATH
#   meson setup build . --cross-file ../amfrt64/build-wine64.txt --buildtype release
#   ninja -C build                      -> build/libmfx64-gen.dll.so (strip it when packaging)
#
# -Dtest_stub=true links the fake test backend instead (vaenc_stub.c); never ship that build.
#
# Copyright 2026 the Neutron project. LGPL-2.1-or-later.

project('libmfx64-gen', ['c'], version: '0.1', license: 'LGPL-2.1-or-later',
        default_options: ['c_std=gnu11', 'warning_level=1'])

fs = import('fs')
cc = meson.get_compiler('c')

# OUR Wine's headers before /usr/include's (see amfrt64/meson.build).
wine_include = fs.parent(fs.parent(find_program('winegcc').full_path())) / 'include'
add_project_arguments('-isystem', wine_include / 'wine' / 'windows', '-isystem', wine_include, language: 'c')

amfrt64_dir = get_option('amfrt64_dir')
if amfrt64_dir == ''
  amfrt64_dir = meson.current_source_dir() / '..' / 'amfrt64'
endif
inc = ['-I' + amfrt64_dir]
if get_option('vpl_headers') != ''
  inc += ['-I' + get_option('vpl_headers')]
endif
cc.has_header('vpl/mfxstructures.h', args: inc, required: true)

deps = [dependency('threads')]

# The backend is plain Linux C: built without winegcc's Windows defines (see amfrt64/meson.build).
backend_args = ['-U_WIN32', '-UWIN32', '-U__WIN32', '-U__WIN32__', '-U_WIN64', '-UWIN64', '-U__WIN64',
                '-U__WIN64__', '-U__WINNT', '-U__WINNT__', '-U__WINESRC__', '-DVAENC_VENDOR_ID=0x8086'] + inc

if get_option('test_stub')
  warning('TEST-ONLY build: linking the fake vaenc_stub.c backend. Never ship this DLL.')
  backend = static_library('vaenc_stub', 'vaenc_stub.c', c_args: backend_args, pic: true, dependencies: deps)
else
  cc.has_header('va/va.h', required: true)
  cc.has_header('va/va_drm.h', required: true)
  backend = static_library('vaenc', amfrt64_dir / 'vaenc.c', c_args: backend_args, pic: true, dependencies: deps)
  deps += cc.find_library('dl')
endif

shared_library('libmfx64-gen.dll', ['mfxgen.c'],
  name_prefix  : '',
  c_args       : inc,
  link_whole   : backend,
  dependencies : deps,
  objects      : 'libmfx64-gen.spec',
  link_args    : ['-lole32', '-luuid', '-ldxguid'],
  install      : true)
