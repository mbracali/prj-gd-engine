// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The GLSL text of every gd00 program (render/shaders.cpp). The SPIR-V forms
// are in the generated gd00_spirv.h (k<Name>VsSpirv / k<Name>FsSpirv).
namespace gd00::shaders {
extern const char* kSpriteVs;
extern const char* kSpriteFs;
extern const char* kBlurVs;
extern const char* kBlurFs;
extern const char* kBrightVs;
extern const char* kBrightFs;
extern const char* kCopyVs;
extern const char* kCopyFs;
extern const char* kPostVs;
extern const char* kPostFs;
}  // namespace gd00::shaders
