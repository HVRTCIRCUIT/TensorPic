# Third-party notices

TensorPic's original source code is licensed under [GNU General Public License v3.0 only (GPL-3.0-only)](../LICENSE). The components listed here retain their own license terms.

## Fonts

| Font | License | Source |
| --- | --- | --- |
| Manrope, Mikhail Sharanda and project authors | [SIL Open Font License 1.1](Manrope-OFL.txt) | [Google Fonts](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/manrope) |
| IBM Plex Mono, IBM Corp. | [SIL Open Font License 1.1](IBM-Plex-Mono-OFL.txt) | [Google Fonts](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/ibmplexmono) |
| Material Symbols Rounded, Google | [Apache License 2.0](Material-Symbols-Apache-2.0.txt) | [Material Design Icons](https://github.com/google/material-design-icons/tree/10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7/variablefont) |

Manrope and IBM Plex Mono are embedded unchanged in the GUI application. Material Symbols Rounded is retained in the source repository with its license. The license statements accompany the font files and the local application build.

## Qt and Microsoft components

TensorPic uses Qt 6 Core, GUI, Quick, Quick Controls, Quick Dialogs, Shader Tools and Qt image format plugins, including WebP. Qt libraries are dynamically linked from the user's Qt installation. Qt's open-source licensing options include the GNU LGPL v3 and GNU GPL v3. See [Qt LGPL v3](Qt-LGPL-3.0.txt), [GNU GPL v3](../LICENSE), [Qt licensing](https://doc.qt.io/qt-6/licensing.html), and [third-party code in Qt](https://doc.qt.io/qt-6/licenses-used-in-qt.html), including image codecs such as libpng, libjpeg-turbo and libwebp. Qt 6.12.1 source packages are available from the [Qt source archive](https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/).

The Windows SDK and Microsoft Visual C++ runtime are subject to Microsoft's own terms. See [Visual C++ redistribution conditions](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files?view=msvc-170).

The source repository excludes Qt, Microsoft runtime binaries and NVIDIA DLLs. A locally deployed executable is a separate binary distribution: anyone distributing it must comply with the applicable Qt and third-party licenses, including the corresponding-source and notice obligations for the particular Qt libraries and plugins shipped. See [Qt's open-source obligations](https://www.qt.io/development/open-source-lgpl-obligations).

## NVIDIA NGX and DLSS

NVIDIA Corporation owns the NVIDIA technology and SDK. The local runtime file is supplied separately by the user; the NGX core is part of the installed NVIDIA driver. See the [NVIDIA RTX SDK license](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt).

The parameter vtable declarations in `src/dlss/ngx_abi.h` follow the NVIDIA NGX ABI described in [nvsdk_ngx_params.h](https://github.com/NVIDIA/DLSS/blob/main/include/nvsdk_ngx_params.h). The inspected code contains no identified NVIDIA SDK sample implementation. The following notice acknowledges the SDK interface declarations:

This software contains source code provided by NVIDIA Corporation.

The original NVIDIA copyright and applicable SDK terms continue to apply to NVIDIA material. TensorPic is an independent experimental project without NVIDIA endorsement. The runtime compatibility build is a third-party modification. The SDK license restricts modification, circumvention of technical limitations and imposing open-source terms on the SDK. Permission and license compatibility for the experimental integration and any binary release require separate review.

## Technical reference

The direct NR integration was developed using information about NGX calling context, capability parameters and ABI from [OptiScaler_DLSSNR, commit 55bdbca](https://github.com/kkyleeb21/OptiScaler_DLSSNR/tree/55bdbca2011139b07cda640ec32bd98bd8aad08f) ([GPL-3.0 license](https://github.com/kkyleeb21/OptiScaler_DLSSNR/blob/55bdbca2011139b07cda640ec32bd98bd8aad08f/LICENSE)).
