project(
    'cz-firmament',
    'c', 'cpp',
    version : '0.1.0',
    meson_version: '>= 0.60.0',
    default_options: [
        'warning_level=2',
        'cpp_std=c++20',
    ]
)

# Images (e.g. the Cuarzo logo), installed to <prefix>/share/Firmament/Assets
ASSETS_INSTALL_DIR = join_paths(get_option('prefix'), get_option('datadir'), 'Firmament/Assets')

add_project_arguments([
    '-DCZ_FIRMAMENT_ASSETS_DIR="@0@"'.format(ASSETS_INSTALL_DIR)
], language: 'cpp')

install_data(
    run_command('find', './assets', '-type', 'f', '-name', '*.png', check : false).stdout().strip().split('\n'),
    install_dir: ASSETS_INSTALL_DIR)

cz_core_dep         = dependency('cz-core', fallback:['cz-core', 'cz_core_dep'])
cz_xdgkit_dep       = dependency('cz-xdgkit', fallback:['cz-xdgkit', 'cz_xdgkit_dep'])
cz_skia_dep         = dependency('cz-skia', fallback:['cz-skia', 'cz_skia_dep'], include_type: 'system')
cz_ream_dep         = dependency('cz-ream', fallback:['cz-ream', 'cz_ream_dep'])
cz_kay_dep          = dependency('cz-kay', fallback:['cz-kay', 'cz_kay_dep'])
cz_marco_dep        = dependency('cz-marco', fallback:['cz-marco', 'cz_marco_dep'])
cz_heaven_dep       = dependency('cz-heaven-bar', fallback:['cz-heaven', 'cz_heaven_bar_dep'])
cz_heaven_client_dep = dependency('cz-heaven-client', fallback:['cz-heaven', 'cz_heaven_client_dep'])
cz_asset_broker_dep = dependency('cz-asset-broker', fallback:['cz-asset-broker', 'cz_asset_broker_dep'])
cz_services_dep     = dependency('cz-services', fallback:['cz-services', 'cz_services_dep'])
wayland_client_dep  = dependency('wayland-client')

# xdg-activation: tokens for the clicks Firmament forwards to apps (Marco keeps its protocol code private)
wayland_scanner     = find_program('wayland-scanner')
wayland_protocols   = dependency('wayland-protocols').get_variable('pkgdatadir')
xdg_activation_xml  = wayland_protocols / 'staging/xdg-activation/xdg-activation-v1.xml'

xdg_activation_header = custom_target('firmament-xdg-activation-v1-header',
    input   : xdg_activation_xml,
    output  : 'firmament-xdg-activation-v1-client.h',
    command : [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])

xdg_activation_code = custom_target('firmament-xdg-activation-v1-code',
    input   : xdg_activation_xml,
    output  : 'firmament-xdg-activation-v1.c',
    command : [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

executable(
    'cz-firmament',
    sources : [run_command('find', './src', '-type', 'f', '-name', '*[.cpp,.c]', check : false).stdout().strip().split('\n'),
               xdg_activation_header, xdg_activation_code],
    include_directories: ['./src'],
    dependencies : [
        cz_core_dep,
        cz_xdgkit_dep,
        cz_skia_dep,
        cz_ream_dep,
        cz_kay_dep,
        cz_marco_dep,
        cz_heaven_dep,
        cz_asset_broker_dep,
        cz_services_dep,
        wayland_client_dep
    ],
    install : true)

executable(
    'cz-firmament-test-client',
    sources : ['test-client/main.cpp'],
    dependencies : [
        cz_core_dep,
        cz_heaven_client_dep
    ],
    install : false) # A test, not for users
