# SPDX-FileCopyrightText: 2026 nisse
# SPDX-License-Identifier: GPL-2.0-or-later

ecm_add_qml_module(plasmasetup_importutil
    URI "org.nisse.setup.importutil"
    GENERATE_PLUGIN_SOURCE
    SOURCES
        importutil.cpp
        importutil.h
)

target_link_libraries(plasmasetup_importutil PRIVATE
    Qt::Core
    Qt::Gui
    Qt::Qml
    KF6::AuthCore
)

ecm_finalize_qml_module(plasmasetup_importutil)
