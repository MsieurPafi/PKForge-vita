// Stubs bruyants (règle 6) des fonctions de Skia que l'API C de SkiaSharp
// référence, mais qui ne sont pas compilées pour la Vita : le GPU (Ganesh,
// pas de backend GXM) et les encodeurs JPEG et WebP (PKForge n'encode qu'en
// PNG). Chaque stub logue son nom une fois et renvoie un échec.
#include "include/core/SkImage.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkJpegEncoder.h"
#include "include/encode/SkWebpEncoder.h"
#include "include/gpu/GrBackendSurface.h"
#include "include/gpu/ganesh/SkImageGanesh.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"

// Log de l'hôte (host/main.c), sur la Vita comme en G0.
extern "C" void probe_log (const char *fmt, ...);

#define VITA_SKIA_STUB(name)                                                         \
	do {                                                                         \
		static bool logged;                                                  \
		if (!logged)                                                         \
			probe_log ("skia : %s non disponible dans ce build (stub)", name); \
		logged = true;                                                       \
	} while (0)

#ifndef PKPROBE_SKIA_GPU // build GPU=1 (U2) : Ganesh est compilé, pas de stubs.
namespace SkSurfaces {
sk_sp<SkSurface> RenderTarget (GrRecordingContext *, skgpu::Budgeted, const SkImageInfo &, int,
		GrSurfaceOrigin, const SkSurfaceProps *, bool)
{
	VITA_SKIA_STUB ("SkSurfaces::RenderTarget");
	return nullptr;
}

sk_sp<SkSurface> WrapBackendTexture (GrRecordingContext *, const GrBackendTexture &, GrSurfaceOrigin, int,
		SkColorType, sk_sp<SkColorSpace>, const SkSurfaceProps *, TextureReleaseProc, ReleaseContext)
{
	VITA_SKIA_STUB ("SkSurfaces::WrapBackendTexture");
	return nullptr;
}

sk_sp<SkSurface> WrapBackendRenderTarget (GrRecordingContext *, const GrBackendRenderTarget &, GrSurfaceOrigin,
		SkColorType, sk_sp<SkColorSpace>, const SkSurfaceProps *, RenderTargetReleaseProc, ReleaseContext)
{
	VITA_SKIA_STUB ("SkSurfaces::WrapBackendRenderTarget");
	return nullptr;
}
} // namespace SkSurfaces

namespace SkImages {
sk_sp<SkImage> AdoptTextureFrom (GrRecordingContext *, const GrBackendTexture &, GrSurfaceOrigin, SkColorType,
		SkAlphaType, sk_sp<SkColorSpace>)
{
	VITA_SKIA_STUB ("SkImages::AdoptTextureFrom");
	return nullptr;
}

sk_sp<SkImage> TextureFromImage (GrDirectContext *, const SkImage *, skgpu::Mipmapped, skgpu::Budgeted)
{
	VITA_SKIA_STUB ("SkImages::TextureFromImage");
	return nullptr;
}

sk_sp<SkImage> BorrowTextureFrom (GrRecordingContext *, const GrBackendTexture &, GrSurfaceOrigin, SkColorType,
		SkAlphaType, sk_sp<SkColorSpace>, TextureReleaseProc, ReleaseContext)
{
	VITA_SKIA_STUB ("SkImages::BorrowTextureFrom");
	return nullptr;
}
} // namespace SkImages
#endif

namespace SkJpegEncoder {
bool Encode (SkWStream *, const SkPixmap &, const Options &)
{
	VITA_SKIA_STUB ("SkJpegEncoder::Encode");
	return false;
}
} // namespace SkJpegEncoder

namespace SkWebpEncoder {
bool Encode (SkWStream *, const SkPixmap &, const Options &)
{
	VITA_SKIA_STUB ("SkWebpEncoder::Encode");
	return false;
}
} // namespace SkWebpEncoder
