// Validates a declarative widget package folder or ZIP and installs it under
// <widgets_dir>/<package-id>. Folder imports reject symlinks/executables; ZIP
// imports additionally enforce entry count/size/ratio/path limits before any
// extraction. Nothing is registered or enabled here.
#pragma once

#include <QString>

#include "widget_package_manifest.h"

namespace fennec::negone {

// Validates and copies `source_dir` into `widgets_dir`. The destination must not
// exist. On success `installed_dir` is the final package directory.
[[nodiscard]] bool import_widget_package_folder(
    const QString& source_dir, const QString& widgets_dir, QString* installed_dir,
    WidgetPackageManifest* manifest, QString* error = nullptr);

// Extracts and validates a ZIP package. Uses the vendored miniz reader and writes
// entries through QFile so non-ASCII destination paths work on Windows.
[[nodiscard]] bool import_widget_package_zip(
    const QString& zip_path, const QString& widgets_dir, QString* installed_dir,
    WidgetPackageManifest* manifest, QString* error = nullptr);

}  // namespace fennec::negone