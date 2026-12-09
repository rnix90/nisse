# SPDX-FileCopyrightText: 2026 nisse
# SPDX-License-Identifier: GPL-2.0-or-later

ecm_add_qml_module(plasmasetup_tpmutil
    URI "org.nisse.setup.tpmutil"
    GENERATE_PLUGIN_SOURCE
    SOURCES
        tpmutil.cpp
        tpmutil.h
)

target_link_libraries(plasmasetup_tpmutil PRIVATE
    Qt::Core
    Qt::Gui
    Qt::Qml
    KF6::AuthCore
)

ecm_finalize_qml_module(plasmasetup_tpmutil)
