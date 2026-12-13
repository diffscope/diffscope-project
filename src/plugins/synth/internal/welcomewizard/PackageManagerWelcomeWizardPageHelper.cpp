// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PackageManagerWelcomeWizardPageHelper.h"

#include <CoreApi/runtimeinterface.h>

#include <synth/internal/PackageManagerController.h>

namespace Synth::Internal {

    PackageManagerWelcomeWizardPageHelper::PackageManagerWelcomeWizardPageHelper(QObject *parent) : QObject(parent) {
    }

    void PackageManagerWelcomeWizardPageHelper::openPackageManager(QWindow *parent) {
        Core::RuntimeInterface::instance()->getFirstObject<PackageManagerController>()->openPackageManager(parent);
    }

}

#include "moc_PackageManagerWelcomeWizardPageHelper.cpp"
