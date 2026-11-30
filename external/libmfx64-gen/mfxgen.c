/*
 * libmfx64-gen.dll: Neutron's Intel Quick Sync runtime, the Windows-facing half.
 *
 * On Windows with an Intel GPU, applications encode through Intel's oneVPL: they ship the DISPATCHER
 * (libvpl.dll; DaVinci Resolve, OBS, HandBrake, FFmpeg builds) and the dispatcher loads the RUNTIME,
 * libmfx64-gen.dll, from the Intel graphics driver's DriverStore folder, which it finds through the
 * "DriverStorePathForVPL" value in the display adapter's class key (win32u writes it for an Intel
 * adapter; the runtime stages this DLL in that folder).
 *
 * This winelib DLL is that runtime: it answers the oneVPL 2.x implementation calls and encodes H.264
 * and HEVC on the host through VA-API (amfrt64's vaenc.c, compiled here for Intel: the iHD / i965
 * drivers Intel desktops use), from system-memory NV12 / P010 frames, IDR and P frames, with CBR,
 * VBR, ICQ or constant QP. No decode, no VPP, no video-memory surfaces, no AV1: the implementation
 * description says so, and an application then does not offer them (as on a Windows machine whose
 * Quick Sync lacks them).
 *
 * When the host cannot encode (no Intel GPU, no libva, a VA-API driver without encoders) the runtime
 * describes NO implementation: the dispatcher finds nothing, the application shows no Quick Sync,
 * exactly as on Windows without Intel's driver. Kill switch: NEUTRON_INTEL_VPL=0 (same result).
 * NEUTRON_VPL_DEBUG=1 logs every call.
 *
 * The oneVPL headers are compiled WITHOUT _WIN32: winegcc defines it, and mfxdefs.h then makes
 * mfxL32 a `long`, which is 64 bits here. Every entry point is declared ms_abi by hand instead.
 *
 * Copyright 2026 the Neutron project. LGPL-2.1-or-later.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "objbase.h"
#include "dxgi.h"

#pragma push_macro("_WIN32")
#pragma push_macro("_WIN64")
#undef _WIN32
#undef _WIN64
#define MFX_DEPRECATED_OFF
#include <vpl/mfxdefs.h>
#include <vpl/mfxcommon.h>
#include <vpl/mfxstructures.h>
#pragma pop_macro("_WIN64")
#pragma pop_macro("_WIN32")

#include "vkenc_backend.h"

#define MFXAPI __attribute__((ms_abi))
typedef struct mfx_session *mfxSession;

#define API_MAJOR 2
#define API_MINOR 13
#define MAX_TASKS 64

C_ASSERT(sizeof(mfxVideoParam) == 0xd0);
C_ASSERT(sizeof(mfxFrameSurface1) == 0xb8);
C_ASSERT(sizeof(mfxBitstream) == 0x48);
C_ASSERT(sizeof(mfxInitializationParam) == 0x28);
C_ASSERT(offsetof(mfxImplDescription, VendorImplID) == 0x134);
C_ASSERT(offsetof(mfxImplDescription, Enc) == 0x1f8);
C_ASSERT(sizeof(mfxImplDescription) == 0x288);

static const char marker[] = "NEUTRON_INTEL_VPL libmfx64-gen";

/* ---- logging -------------------------------------------------------------------------------- */

static int debug_on(void)
{
    static int v = -1;
    if (v < 0) { const char *e = getenv("NEUTRON_VPL_DEBUG"); v = e && e[0] == '1'; }
    return v;
}

static void say(int debug, const char *fmt, ...)
{
    va_list args;
    if (debug && !debug_on()) return;
    va_start(args, fmt);
    fputs("libmfx-gen: ", stderr);
    vfprintf(stderr, fmt, args);
    fputc('\n', stderr);
    va_end(args);
}
#define INFO(...)  say(0, __VA_ARGS__)
#define TRACE(...) say(1, __VA_ARGS__)

static int killed(void)
{
    const char *e = getenv("NEUTRON_INTEL_VPL");
    return e && e[0] == '0';
}

/* ---- the device and what it encodes --------------------------------------------------------- */

struct device
{
    int done;
    struct enc_probe h264, hevc;
    uint32_t device_id;
    uint32_t adapter;             /* DXGI adapter index of the Intel adapter (mfxImplDescription.VendorImplID) */
    LUID luid;
    int luid_valid;
    char name[256];
};
static struct device dev;
static pthread_mutex_t dev_lock = PTHREAD_MUTEX_INITIALIZER;

/* Intel's runtime numbers the implementation by DXGI adapter; applications (Resolve) hand the number to
 * IDXGIFactory::EnumAdapters. dxgi.dll is loaded on demand: the DLL must load where there is none. */
static void find_dxgi_adapter(struct device *d)
{
    HRESULT (WINAPI *create)(REFIID, void **);
    IDXGIFactory1 *factory = NULL;
    IDXGIAdapter1 *adapter;
    HMODULE dxgi;
    UINT i;

    if (!(dxgi = LoadLibraryA("dxgi.dll"))) return;
    if (!(create = (void *)GetProcAddress(dxgi, "CreateDXGIFactory1"))) return;
    if (FAILED(create(&IID_IDXGIFactory1, (void **)&factory)) || !factory) return;
    for (i = 0; IDXGIFactory1_EnumAdapters1(factory, i, &adapter) == S_OK; i++)
    {
        DXGI_ADAPTER_DESC1 desc;
        int match = 0;

        if (SUCCEEDED(IDXGIAdapter1_GetDesc1(adapter, &desc)) && desc.VendorId == 0x8086
                && (!d->device_id || desc.DeviceId == d->device_id || !d->luid_valid))
        {
            match = desc.DeviceId == d->device_id || !d->luid_valid;
            if (match)
            {
                d->adapter = i;
                d->luid = desc.AdapterLuid;
                d->luid_valid = 1;
                if (!d->device_id) d->device_id = desc.DeviceId;
            }
        }
        IDXGIAdapter1_Release(adapter);
        if (match && desc.DeviceId == d->device_id) break;
    }
    IDXGIFactory1_Release(factory);
}

static const struct device *get_device(void)
{
    pthread_mutex_lock(&dev_lock);
    if (!dev.done)
    {
        vaenc_probe(VKENC_CODEC_H264, &dev.h264);
        vaenc_probe(VKENC_CODEC_HEVC, &dev.hevc);
        dev.device_id = dev.h264.caps.device_id ? dev.h264.caps.device_id : dev.hevc.caps.device_id;
        snprintf(dev.name, sizeof(dev.name), "%s",
                 dev.h264.caps.device_name[0] ? dev.h264.caps.device_name : dev.hevc.caps.device_name);
        find_dxgi_adapter(&dev);
        INFO("%s: H.264 %s, HEVC %s%s; device %04x, DXGI adapter %u (%s)", marker,
             dev.h264.caps.available ? "yes" : dev.h264.caps.reason,
             dev.hevc.caps.available ? "yes" : dev.hevc.caps.reason,
             dev.hevc.caps.available && dev.hevc.caps.supports_10bit ? " (10-bit too)" : "",
             dev.device_id, dev.adapter, dev.name);
        dev.done = 1;
    }
    pthread_mutex_unlock(&dev_lock);
    return &dev;
}

static const vkenc_caps *codec_caps(mfxU32 codec_id)
{
    const struct device *d = get_device();
    if (codec_id == MFX_CODEC_AVC) return &d->h264.caps;
    if (codec_id == MFX_CODEC_HEVC) return &d->hevc.caps;
    return NULL;
}

/* mfxPlatform.CodeName from the PCI device id's family byte; unknown families stay MFX_PLATFORM_UNKNOWN. */
static mfxU16 platform_code(uint32_t id)
{
    switch (id >> 8)
    {
    case 0x19: return 7;   /* Skylake */
    case 0x5a: return 8;   /* Apollo Lake */
    case 0x59: return 9;   /* Kaby Lake */
    case 0x31: return 10;  /* Gemini Lake */
    case 0x3e: case 0x9b: return 11;  /* Coffee Lake, Comet Lake */
    case 0x8a: return 30;  /* Ice Lake */
    case 0x4e: return 32;  /* Jasper Lake */
    case 0x9a: case 0x49: return 40;  /* Tiger Lake, DG1 */
    case 0x4c: return 42;  /* Rocket Lake */
    case 0x46: return id == 0x4680 || id == 0x4682 || id == 0x4688 || id == 0x468a || id == 0x4690
                      || id == 0x4692 || id == 0x4693 ? 43 : 44;  /* Alder Lake S / P */
    case 0xa7: return 43;  /* Raptor Lake */
    case 0x56: return 46;  /* DG2 (Arc A) */
    case 0x7d: return 51;  /* Meteor Lake */
    case 0xe2: return 52;  /* Battlemage (Arc B) */
    case 0x64: return 53;  /* Lunar Lake */
    case 0xb6: return 54;  /* Arrow Lake */
    default:   return 0;
    }
}

static int is_discrete(uint32_t id)
{
    return (id >> 8) == 0x56 || (id >> 8) == 0xe2 || (id >> 8) == 0x49;
}

/* ---- implementation description ------------------------------------------------------------- */

static struct
{
    int done;
    mfxImplDescription impl;
    struct encoder codecs[2];
    struct encprofile profiles[2][3];
    struct encmemdesc mem[2][3];
    mfxU32 formats[2][3];
    mfxAccelerationMode modes[1];
    mfxExtendedDeviceId ext;
    mfxHDL impl_list[1], ext_list[1], func_list[1];
    mfxImplementedFunctions funcs;
} desc;

static mfxChar *function_names[] =
{
    (mfxChar *)"MFXInitialize", (mfxChar *)"MFXClose", (mfxChar *)"MFXQueryIMPL", (mfxChar *)"MFXQueryVersion",
    (mfxChar *)"MFXQueryImplsDescription", (mfxChar *)"MFXReleaseImplDescription",
    (mfxChar *)"MFXVideoCORE_QueryPlatform", (mfxChar *)"MFXVideoCORE_SyncOperation",
    (mfxChar *)"MFXVideoCORE_SetFrameAllocator",
    (mfxChar *)"MFXVideoENCODE_Query", (mfxChar *)"MFXVideoENCODE_QueryIOSurf", (mfxChar *)"MFXVideoENCODE_Init",
    (mfxChar *)"MFXVideoENCODE_Close", (mfxChar *)"MFXVideoENCODE_GetVideoParam",
    (mfxChar *)"MFXVideoENCODE_GetEncodeStat", (mfxChar *)"MFXVideoENCODE_EncodeFrameAsync",
};

static void add_profile(int c, mfxU32 profile, mfxU32 fourcc, const vkenc_caps *caps)
{
    struct encoder *codec = &desc.codecs[c];
    int p = codec->NumProfiles++;
    struct encmemdesc *mem = &desc.mem[c][p];

    desc.formats[c][p] = fourcc;
    mem->MemHandleType = MFX_RESOURCE_SYSTEM_SURFACE;
    mem->Width.Min = caps->min_width ? caps->min_width : 16;
    mem->Width.Max = caps->max_width ? caps->max_width : 4096;
    mem->Width.Step = 2;
    mem->Height.Min = caps->min_height ? caps->min_height : 16;
    mem->Height.Max = caps->max_height ? caps->max_height : 4096;
    mem->Height.Step = 2;
    mem->NumColorFormats = 1;
    mem->ColorFormats = &desc.formats[c][p];
    desc.profiles[c][p].Profile = profile;
    desc.profiles[c][p].NumMemTypes = 1;
    desc.profiles[c][p].MemDesc = mem;
    codec->Profiles = desc.profiles[c];
}

/* Returns 0 when there is nothing to describe (the host cannot encode, or the kill switch). */
static int build_description(void)
{
    const struct device *d;
    mfxImplDescription *impl = &desc.impl;
    int c = 0;

    if (killed()) return 0;
    d = get_device();
    if (!d->h264.caps.available && !d->hevc.caps.available) return 0;
    if (desc.done) return 1;

    memset(&desc, 0, sizeof(desc));
    impl->Version.Version = MFX_IMPLDESCRIPTION_VERSION;
    impl->Impl = MFX_IMPL_TYPE_HARDWARE;
    impl->AccelerationMode = MFX_ACCEL_MODE_VIA_D3D11;
    impl->ApiVersion.Major = API_MAJOR;
    impl->ApiVersion.Minor = API_MINOR;
    strcpy((char *)impl->ImplName, "mfx-gen");
    strcpy((char *)impl->License, "LGPL-2.1-or-later (Neutron); VA-API driver: its own");
    strcpy((char *)impl->Keywords, "MSDK,x86,x86-64");
    impl->VendorID = 0x8086;
    impl->VendorImplID = d->adapter;
    impl->Dev.Version.Version = MFX_DEVICEDESCRIPTION_VERSION;
    impl->Dev.MediaAdapterType = is_discrete(d->device_id) ? MFX_MEDIA_DISCRETE : MFX_MEDIA_INTEGRATED;
    snprintf((char *)impl->Dev.DeviceID, sizeof(impl->Dev.DeviceID), "%x/%u", d->device_id, d->adapter);
    impl->Dec.Version.Version = MFX_DECODERDESCRIPTION_VERSION;
    impl->VPP.Version.Version = MFX_VPPDESCRIPTION_VERSION;
    impl->Enc.Version.Version = MFX_ENCODERDESCRIPTION_VERSION;
    if (d->h264.caps.available)
    {
        desc.codecs[c].CodecID = MFX_CODEC_AVC;
        desc.codecs[c].MaxcodecLevel = MFX_LEVEL_AVC_52;
        add_profile(c, MFX_PROFILE_AVC_HIGH, MFX_FOURCC_NV12, &d->h264.caps);
        add_profile(c, MFX_PROFILE_AVC_MAIN, MFX_FOURCC_NV12, &d->h264.caps);
        add_profile(c, MFX_PROFILE_AVC_BASELINE, MFX_FOURCC_NV12, &d->h264.caps);
        c++;
    }
    if (d->hevc.caps.available)
    {
        desc.codecs[c].CodecID = MFX_CODEC_HEVC;
        desc.codecs[c].MaxcodecLevel = MFX_LEVEL_HEVC_62;
        add_profile(c, MFX_PROFILE_HEVC_MAIN, MFX_FOURCC_NV12, &d->hevc.caps);
        if (d->hevc.caps.supports_10bit) add_profile(c, MFX_PROFILE_HEVC_MAIN10, MFX_FOURCC_P010, &d->hevc.caps);
        c++;
    }
    impl->Enc.NumCodecs = c;
    impl->Enc.Codecs = desc.codecs;
    desc.modes[0] = MFX_ACCEL_MODE_VIA_D3D11;
    impl->AccelerationModeDescription.Version.Version = MFX_ACCELERATIONMODESCRIPTION_VERSION;
    impl->AccelerationModeDescription.NumAccelerationModes = 1;
    impl->AccelerationModeDescription.Mode = desc.modes;
    impl->PoolPolicies.Version.Version = MFX_POOLPOLICYDESCRIPTION_VERSION;

    desc.ext.Version.Version = MFX_EXTENDEDDEVICEID_VERSION;
    desc.ext.VendorID = 0x8086;
    desc.ext.DeviceID = d->device_id;
    desc.ext.LUIDValid = d->luid_valid;
    desc.ext.LUIDDeviceNodeMask = 1;
    memcpy(desc.ext.DeviceLUID, &d->luid, sizeof(d->luid));
    snprintf((char *)desc.ext.DeviceName, sizeof(desc.ext.DeviceName), "%.100s", d->name);

    desc.funcs.NumFunctions = ARRAY_SIZE(function_names);
    desc.funcs.FunctionsName = function_names;
    desc.impl_list[0] = &desc.impl;
    desc.ext_list[0] = &desc.ext;
    desc.func_list[0] = &desc.funcs;
    desc.done = 1;
    return 1;
}

mfxHDL * MFXAPI MFXQueryImplsDescription(mfxImplCapsDeliveryFormat format, mfxU32 *num_impls)
{
    TRACE("MFXQueryImplsDescription(format %d)", format);
    if (!num_impls) return NULL;
    *num_impls = 0;
    if (!build_description())
    {
        INFO("%s: no implementation described (%s)", marker,
             killed() ? "NEUTRON_INTEL_VPL=0" : "the host has no Intel VA-API encoder");
        return NULL;
    }
    *num_impls = 1;
    switch (format)
    {
    case MFX_IMPLCAPS_IMPLDESCSTRUCTURE:    return desc.impl_list;
    case MFX_IMPLCAPS_IMPLEMENTEDFUNCTIONS: return desc.func_list;
    case MFX_IMPLCAPS_DEVICE_ID_EXTENDED:   return desc.ext_list;
    default: *num_impls = 0; return NULL;
    }
}

mfxStatus MFXAPI MFXReleaseImplDescription(mfxHDL hdl)
{
    TRACE("MFXReleaseImplDescription(%p)", hdl);
    return MFX_ERR_NONE;
}

/* ---- sessions ------------------------------------------------------------------------------- */

struct task
{
    mfxU32 seq;                   /* 0 = free */
    mfxBitstream *bs;
    mfxU64 timestamp;
    int done;
    mfxStatus status;
};

struct mfx_session
{
    uint32_t magic;
    pthread_mutex_t lock;
    struct vaenc *enc;
    mfxVideoParam par;            /* as initialized (no extended buffers) */
    vkenc_params vk;
    uint32_t pitch_bytes;
    uint8_t *scratch;
    mfxU32 next_seq, next_out;    /* sequence numbers: next submitted, next packet due */
    mfxU32 frames;
    mfxU64 bytes;
    struct task tasks[MAX_TASKS];
};
#define SESSION_MAGIC 0x4e56504c  /* "NVPL" */

static int valid(mfxSession s)
{
    return s && s->magic == SESSION_MAGIC;
}

mfxStatus MFXAPI MFXInitialize(mfxInitializationParam par, mfxSession *session)
{
    struct mfx_session *s;

    TRACE("MFXInitialize(accel %#x, adapter %u, ext %u)", par.AccelerationMode, par.VendorImplID, par.NumExtParam);
    if (!session) return MFX_ERR_NULL_PTR;
    *session = NULL;
    if (!build_description()) return MFX_ERR_UNSUPPORTED;
    if (par.AccelerationMode && par.AccelerationMode != MFX_ACCEL_MODE_VIA_D3D11) return MFX_ERR_UNSUPPORTED;
    if (!(s = calloc(1, sizeof(*s)))) return MFX_ERR_MEMORY_ALLOC;
    s->magic = SESSION_MAGIC;
    pthread_mutex_init(&s->lock, NULL);
    s->next_seq = s->next_out = 1;
    *session = s;
    INFO("session %p on %s", s, get_device()->name);
    return MFX_ERR_NONE;
}

static void close_encoder(struct mfx_session *s)
{
    if (s->enc)
    {
        vaenc_drain(s->enc);
        vaenc_destroy(s->enc);
        s->enc = NULL;
    }
    free(s->scratch);
    s->scratch = NULL;
    memset(s->tasks, 0, sizeof(s->tasks));
}

mfxStatus MFXAPI MFXClose(mfxSession s)
{
    TRACE("MFXClose(%p)", s);
    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    close_encoder(s);
    s->magic = 0;
    pthread_mutex_destroy(&s->lock);
    free(s);
    return MFX_ERR_NONE;
}

mfxStatus MFXAPI MFXQueryIMPL(mfxSession s, mfxIMPL *impl)
{
    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!impl) return MFX_ERR_NULL_PTR;
    *impl = MFX_IMPL_HARDWARE | MFX_IMPL_VIA_D3D11;
    return MFX_ERR_NONE;
}

mfxStatus MFXAPI MFXQueryVersion(mfxSession s, mfxVersion *version)
{
    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!version) return MFX_ERR_NULL_PTR;
    version->Major = API_MAJOR;
    version->Minor = API_MINOR;
    return MFX_ERR_NONE;
}

mfxStatus MFXAPI MFXVideoCORE_QueryPlatform(mfxSession s, mfxPlatform *platform)
{
    const struct device *d = get_device();

    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!platform) return MFX_ERR_NULL_PTR;
    memset(platform, 0, sizeof(*platform));
    platform->CodeName = platform_code(d->device_id);
    platform->DeviceId = d->device_id;
    platform->MediaAdapterType = is_discrete(d->device_id) ? MFX_MEDIA_DISCRETE : MFX_MEDIA_INTEGRATED;
    TRACE("QueryPlatform -> code %u device %04x", platform->CodeName, platform->DeviceId);
    return MFX_ERR_NONE;
}

/* Frames are read from the application's memory at EncodeFrameAsync and never allocated here, so an external
 * allocator has nothing to do; a device handle is not needed either (VA-API has its own device). */
mfxStatus MFXAPI MFXVideoCORE_SetFrameAllocator(mfxSession s, void *allocator)
{
    TRACE("SetFrameAllocator(%p)", allocator);
    return valid(s) ? MFX_ERR_NONE : MFX_ERR_INVALID_HANDLE;
}

mfxStatus MFXAPI MFXVideoCORE_SetHandle(mfxSession s, mfxHandleType type, mfxHDL hdl)
{
    TRACE("SetHandle(type %d, %p)", type, hdl);
    return valid(s) ? MFX_ERR_NONE : MFX_ERR_INVALID_HANDLE;
}

mfxStatus MFXAPI MFXVideoCORE_GetHandle(mfxSession s, mfxHandleType type, mfxHDL *hdl)
{
    TRACE("GetHandle(type %d)", type);
    return valid(s) ? MFX_ERR_NOT_FOUND : MFX_ERR_INVALID_HANDLE;
}

/* ---- encoder parameters --------------------------------------------------------------------- */

static mfxU32 mult(const mfxVideoParam *par)
{
    return par->mfx.BRCParamMultiplier ? par->mfx.BRCParamMultiplier : 1;
}

static mfxExtBuffer *find_ext(const mfxVideoParam *par, mfxU32 id)
{
    mfxU16 i;
    if (!par->ExtParam) return NULL;
    for (i = 0; i < par->NumExtParam; i++)
        if (par->ExtParam[i] && par->ExtParam[i]->BufferId == id) return par->ExtParam[i];
    return NULL;
}

/* Checks `in` and writes the parameters this encoder would use to `out` (which may be `in`). Returns
 * MFX_ERR_NONE, MFX_WRN_INCOMPATIBLE_VIDEO_PARAM (values were corrected) or MFX_ERR_UNSUPPORTED (the
 * unsupported fields are zeroed in `out`, as the API asks). */
static mfxStatus check_params(const mfxVideoParam *in, mfxVideoParam *out)
{
    const vkenc_caps *caps;
    mfxInfoMFX *m;
    mfxStatus ret = MFX_ERR_NONE;
    mfxU16 profile, i;
    mfxU32 w, h;

    if (out != in)
    {
        out->mfx = in->mfx;
        out->AsyncDepth = in->AsyncDepth;
        out->IOPattern = in->IOPattern;
        out->Protected = in->Protected;
    }
    m = &out->mfx;
    if (debug_on())
    {
        TRACE("  params: codec %.4s profile %u level %u %ux%u crop %ux%u fourcc %.4s depth %u fps %u/%u rc %u "
              "target %u max %u qpi %u mult %u gop %u refdist %u idr %u lowpower %#x usage %u async %u io %#x ext %u",
              (const char *)&m->CodecId, m->CodecProfile, m->CodecLevel, m->FrameInfo.Width, m->FrameInfo.Height,
              m->FrameInfo.CropW, m->FrameInfo.CropH, (const char *)&m->FrameInfo.FourCC, m->FrameInfo.BitDepthLuma,
              m->FrameInfo.FrameRateExtN, m->FrameInfo.FrameRateExtD, m->RateControlMethod, m->TargetKbps, m->MaxKbps,
              m->QPI, m->BRCParamMultiplier, m->GopPicSize, m->GopRefDist, m->IdrInterval, m->LowPower,
              m->TargetUsage, in->AsyncDepth, in->IOPattern, in->NumExtParam);
        for (i = 0; in->ExtParam && i < in->NumExtParam; i++)
            if (in->ExtParam[i]) TRACE("  ext buffer %.4s size %u", (const char *)&in->ExtParam[i]->BufferId,
                                       in->ExtParam[i]->BufferSz);
    }

    if (!(caps = codec_caps(m->CodecId)) || !caps->available)
    {
        m->CodecId = 0;
        return MFX_ERR_UNSUPPORTED;
    }
    profile = m->CodecProfile & 0xff;
    if (m->CodecId == MFX_CODEC_AVC)
    {
        if (profile && profile != 66 && profile != 77 && profile != 100) { m->CodecProfile = 0; ret = MFX_ERR_UNSUPPORTED; }
        if (m->FrameInfo.FourCC != MFX_FOURCC_NV12) { m->FrameInfo.FourCC = 0; ret = MFX_ERR_UNSUPPORTED; }
    }
    else
    {
        int ten = m->FrameInfo.FourCC == MFX_FOURCC_P010;
        if (m->FrameInfo.FourCC != MFX_FOURCC_NV12 && !(ten && caps->supports_10bit))
        { m->FrameInfo.FourCC = 0; ret = MFX_ERR_UNSUPPORTED; }
        else if (m->CodecProfile && m->CodecProfile != (ten ? MFX_PROFILE_HEVC_MAIN10 : MFX_PROFILE_HEVC_MAIN))
        { m->CodecProfile = 0; ret = MFX_ERR_UNSUPPORTED; }
    }
    if (m->FrameInfo.ChromaFormat && m->FrameInfo.ChromaFormat != MFX_CHROMAFORMAT_YUV420)
    { m->FrameInfo.ChromaFormat = 0; ret = MFX_ERR_UNSUPPORTED; }
    w = m->FrameInfo.CropW ? m->FrameInfo.CropW : m->FrameInfo.Width;
    h = m->FrameInfo.CropH ? m->FrameInfo.CropH : m->FrameInfo.Height;
    if (!w || !h || (caps->max_width && w > caps->max_width) || (caps->max_height && h > caps->max_height))
    { m->FrameInfo.Width = m->FrameInfo.Height = 0; ret = MFX_ERR_UNSUPPORTED; }
    switch (m->RateControlMethod)
    {
    case MFX_RATECONTROL_CBR:
    case MFX_RATECONTROL_VBR:
        if (!caps->supports_cbr && !caps->supports_vbr) { m->RateControlMethod = 0; ret = MFX_ERR_UNSUPPORTED; }
        break;
    case MFX_RATECONTROL_ICQ:
        if (!caps->supports_icq && !caps->supports_cqp) { m->RateControlMethod = 0; ret = MFX_ERR_UNSUPPORTED; }
        break;
    case MFX_RATECONTROL_CQP:
        if (!caps->supports_cqp) { m->RateControlMethod = 0; ret = MFX_ERR_UNSUPPORTED; }
        break;
    default:
        m->RateControlMethod = 0;
        ret = MFX_ERR_UNSUPPORTED;
    }
    if (!(out->IOPattern & MFX_IOPATTERN_IN_SYSTEM_MEMORY) && out->IOPattern)
    { out->IOPattern = 0; ret = MFX_ERR_UNSUPPORTED; }
    if (ret) return ret;

    /* What this encoder does differently from what was asked: corrected, with the warning. */
    if (m->GopRefDist > 1) { m->GopRefDist = 1; ret = MFX_WRN_INCOMPATIBLE_VIDEO_PARAM; }   /* no B frames */
    if (m->NumRefFrame > 1) { m->NumRefFrame = 1; ret = MFX_WRN_INCOMPATIBLE_VIDEO_PARAM; }
    if (m->NumSlice > 1) { m->NumSlice = 1; ret = MFX_WRN_INCOMPATIBLE_VIDEO_PARAM; }
    if (m->FrameInfo.PicStruct > MFX_PICSTRUCT_PROGRESSIVE)
    { m->FrameInfo.PicStruct = MFX_PICSTRUCT_PROGRESSIVE; ret = MFX_WRN_INCOMPATIBLE_VIDEO_PARAM; }
    return ret;
}

mfxStatus MFXAPI MFXVideoENCODE_Query(mfxSession s, mfxVideoParam *in, mfxVideoParam *out)
{
    mfxStatus ret;

    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!out) return MFX_ERR_NULL_PTR;
    if (!in)
    {
        /* "which fields can be configured": every field this encoder reads is marked with a nonzero value */
        mfxU32 codec = out->mfx.CodecId;
        memset(&out->mfx, 0, sizeof(out->mfx));
        out->mfx.CodecId = codec;
        out->mfx.CodecProfile = out->mfx.CodecLevel = out->mfx.RateControlMethod = out->mfx.TargetKbps = 1;
        out->mfx.MaxKbps = out->mfx.GopPicSize = out->mfx.TargetUsage = out->mfx.BRCParamMultiplier = 1;
        out->mfx.FrameInfo.FourCC = out->mfx.FrameInfo.Width = out->mfx.FrameInfo.Height = 1;
        out->mfx.FrameInfo.CropW = out->mfx.FrameInfo.CropH = out->mfx.FrameInfo.ChromaFormat = 1;
        out->mfx.FrameInfo.FrameRateExtN = out->mfx.FrameInfo.FrameRateExtD = 1;
        out->mfx.FrameInfo.AspectRatioW = out->mfx.FrameInfo.AspectRatioH = out->mfx.FrameInfo.PicStruct = 1;
        out->AsyncDepth = out->IOPattern = 1;
        return codec_caps(codec) && codec_caps(codec)->available ? MFX_ERR_NONE : MFX_ERR_UNSUPPORTED;
    }
    ret = check_params(in, out);
    TRACE("ENCODE_Query -> %d", ret);
    return ret;
}

mfxStatus MFXAPI MFXVideoENCODE_QueryIOSurf(mfxSession s, mfxVideoParam *par, mfxFrameAllocRequest *request)
{
    mfxVideoParam tmp;
    mfxStatus ret;

    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!par || !request) return MFX_ERR_NULL_PTR;
    tmp = *par;
    if ((ret = check_params(par, &tmp)) < 0) return MFX_ERR_INVALID_VIDEO_PARAM;
    memset(request, 0, sizeof(*request));
    request->Info = par->mfx.FrameInfo;
    request->NumFrameMin = request->NumFrameSuggested = (par->AsyncDepth ? par->AsyncDepth : 1) + 1;
    request->Type = MFX_MEMTYPE_FROM_ENCODE | MFX_MEMTYPE_SYSTEM_MEMORY | MFX_MEMTYPE_EXTERNAL_FRAME;
    TRACE("ENCODE_QueryIOSurf -> %u frames, %d", request->NumFrameMin, ret);
    return ret;
}

mfxStatus MFXAPI MFXVideoENCODE_Init(mfxSession s, mfxVideoParam *par)
{
    mfxExtVideoSignalInfo *vsi;
    vkenc_params *vk;
    mfxVideoParam checked;
    mfxStatus ret;
    char err[256] = "";

    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!par) return MFX_ERR_NULL_PTR;
    if (s->enc) return MFX_ERR_UNDEFINED_BEHAVIOR;
    checked = *par;
    if ((ret = check_params(par, &checked)) < 0)
    {
        INFO("ENCODE_Init: unsupported parameters");
        return MFX_ERR_INVALID_VIDEO_PARAM;
    }
    checked.ExtParam = NULL;
    checked.NumExtParam = 0;

    vk = &s->vk;
    memset(vk, 0, sizeof(*vk));
    vk->codec = checked.mfx.CodecId == MFX_CODEC_HEVC ? VKENC_CODEC_HEVC : VKENC_CODEC_H264;
    vk->format = checked.mfx.FrameInfo.FourCC == MFX_FOURCC_P010 ? VKENC_FMT_P010 : VKENC_FMT_NV12;
    vk->width = checked.mfx.FrameInfo.CropW ? checked.mfx.FrameInfo.CropW : checked.mfx.FrameInfo.Width;
    vk->height = checked.mfx.FrameInfo.CropH ? checked.mfx.FrameInfo.CropH : checked.mfx.FrameInfo.Height;
    vk->fps_num = checked.mfx.FrameInfo.FrameRateExtN;
    vk->fps_den = checked.mfx.FrameInfo.FrameRateExtD;
    vk->sar_num = checked.mfx.FrameInfo.AspectRatioW;
    vk->sar_den = checked.mfx.FrameInfo.AspectRatioH;
    switch (checked.mfx.RateControlMethod)
    {
    case MFX_RATECONTROL_VBR:
        vk->rc = VKENC_RC_VBR;
        vk->target_bitrate = (uint64_t)checked.mfx.TargetKbps * mult(&checked) * 1000;
        vk->peak_bitrate = (uint64_t)checked.mfx.MaxKbps * mult(&checked) * 1000;
        break;
    case MFX_RATECONTROL_ICQ:
        vk->rc = VKENC_RC_ICQ;
        vk->quality = checked.mfx.ICQQuality;
        break;
    case MFX_RATECONTROL_CQP:
        vk->rc = VKENC_RC_CQP;    /* one QP for every frame: the P-frame QP, most of the stream */
        vk->quality = checked.mfx.QPP ? checked.mfx.QPP : checked.mfx.QPI;
        break;
    default:
        vk->rc = VKENC_RC_CBR;
        vk->target_bitrate = (uint64_t)checked.mfx.TargetKbps * mult(&checked) * 1000;
    }
    vk->idr_period = checked.mfx.GopPicSize;
    if (vk->codec == VKENC_CODEC_H264)
    {
        vk->profile = checked.mfx.CodecProfile & 0xff ? checked.mfx.CodecProfile & 0xff : 100;
        vk->level = checked.mfx.CodecLevel;
    }
    else
    {
        vk->profile = vk->format == VKENC_FMT_P010 ? 2 : 1;
        vk->level = (checked.mfx.CodecLevel & 0xff) * 3;
        vk->tier = !!(checked.mfx.CodecLevel & MFX_TIER_HEVC_HIGH);
    }
    vk->color_primaries = vk->transfer_characteristics = vk->matrix_coefficients = -1;
    if ((vsi = (mfxExtVideoSignalInfo *)find_ext(par, MFX_EXTBUFF_VIDEO_SIGNAL_INFO)))
    {
        vk->full_range = vsi->VideoFullRange;
        if (vsi->ColourDescriptionPresent)
        {
            vk->color_primaries = vsi->ColourPrimaries;
            vk->transfer_characteristics = vsi->TransferCharacteristics;
            vk->matrix_coefficients = vsi->MatrixCoefficients;
        }
    }

    if (vaenc_create(vk, &s->enc, err, sizeof(err)))
    {
        INFO("ENCODE_Init failed: %s", err);
        s->enc = NULL;
        return MFX_ERR_DEVICE_FAILED;
    }
    checked.mfx.GopRefDist = 1;
    checked.mfx.NumRefFrame = 1;
    checked.mfx.NumSlice = 1;
    if (!checked.AsyncDepth) checked.AsyncDepth = 1;
    if (!checked.mfx.FrameInfo.PicStruct) checked.mfx.FrameInfo.PicStruct = MFX_PICSTRUCT_PROGRESSIVE;
    if (!checked.mfx.CodecProfile) checked.mfx.CodecProfile = vk->codec == VKENC_CODEC_H264 ? 100 : vk->profile;
    {
        /* twice the raw frame: no access unit comes close at any quantizer the rate controls reach */
        uint64_t bytes = (uint64_t)vk->width * vk->height * 3 * (vk->format == VKENC_FMT_P010 ? 2 : 1);
        uint64_t kb = (bytes + 999) / 1000 / mult(&checked) + 1;
        checked.mfx.BufferSizeInKB = kb > 0xffff ? 0xffff : kb;
    }
    s->par = checked;
    s->pitch_bytes = vk->width * (vk->format == VKENC_FMT_P010 ? 2 : 1);
    s->next_seq = s->next_out = 1;
    s->frames = 0;
    s->bytes = 0;
    INFO("ENCODE_Init: %s %ux%u %u/%u fps, rate control %u, quality %u, %llu bit/s -> %d",
         vk->codec == VKENC_CODEC_HEVC ? "HEVC" : "H.264", vk->width, vk->height, vk->fps_num, vk->fps_den,
         checked.mfx.RateControlMethod, vk->quality, (unsigned long long)vk->target_bitrate, ret);
    return ret;
}

mfxStatus MFXAPI MFXVideoENCODE_Reset(mfxSession s, mfxVideoParam *par)
{
    TRACE("ENCODE_Reset");
    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    return MFX_ERR_INCOMPATIBLE_VIDEO_PARAM;   /* the documented answer when a reset needs a new Init */
}

mfxStatus MFXAPI MFXVideoENCODE_Close(mfxSession s)
{
    TRACE("ENCODE_Close");
    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!s->enc) return MFX_ERR_NOT_INITIALIZED;
    pthread_mutex_lock(&s->lock);
    close_encoder(s);
    pthread_mutex_unlock(&s->lock);
    INFO("ENCODE_Close: %u frames, %llu bytes", s->frames, (unsigned long long)s->bytes);
    return MFX_ERR_NONE;
}

/* The next NAL unit (with its start code) of an Annex-B buffer; returns its type through *first, 0 at the end. */
static size_t next_nal(const uint8_t *data, size_t size, size_t pos, size_t *start, const uint8_t **first)
{
    size_t i, begin = size;

    for (i = pos; i + 3 < size; i++)
        if (!data[i] && !data[i + 1] && (data[i + 2] == 1 || (!data[i + 2] && data[i + 3] == 1))) { begin = i; break; }
    if (begin == size) return 0;
    i = begin + (data[begin + 2] == 1 ? 3 : 4);
    *first = data + i;
    *start = begin;
    for (; i + 2 < size; i++)
        if (!data[i] && !data[i + 1] && (data[i + 2] == 1 || (i + 3 < size && !data[i + 2] && data[i + 3] == 1)))
            return i;
    return size;
}

static mfxStatus copy_header(mfxU8 *dst, mfxU16 *dst_size, const uint8_t *src, size_t size)
{
    if (!dst || *dst_size < size) { *dst_size = size; return MFX_ERR_NOT_ENOUGH_BUFFER; }
    memcpy(dst, src, size);
    *dst_size = size;
    return MFX_ERR_NONE;
}

mfxStatus MFXAPI MFXVideoENCODE_GetVideoParam(mfxSession s, mfxVideoParam *par)
{
    mfxExtCodingOptionSPSPPS *sp;
    mfxExtCodingOptionVPS *vp;
    mfxExtBuffer **ext;
    const uint8_t *hdr = NULL, *first;
    size_t hdr_size = 0, pos = 0, start, end;
    mfxStatus ret = MFX_ERR_NONE, r;
    mfxU16 next;
    int hevc, own;

    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!par) return MFX_ERR_NULL_PTR;
    if (!s->enc) return MFX_ERR_NOT_INITIALIZED;
    ext = par->ExtParam;
    next = par->NumExtParam;
    *par = s->par;
    par->ExtParam = ext;
    par->NumExtParam = next;
    hevc = s->vk.codec == VKENC_CODEC_HEVC;
    sp = (mfxExtCodingOptionSPSPPS *)find_ext(par, MFX_EXTBUFF_CODING_OPTION_SPSPPS);
    vp = (mfxExtCodingOptionVPS *)find_ext(par, MFX_EXTBUFF_CODING_OPTION_VPS);
    own = vaenc_sequence_header(s->enc, &hdr, &hdr_size);
    if (own < 0) hdr_size = 0;
    if (own == 1) INFO("GetVideoParam: the VA-API driver writes its own parameter sets; reporting ours");
    while ((end = next_nal(hdr, hdr_size, pos, &start, &first)))
    {
        int type = hevc ? (first[0] >> 1) & 0x3f : first[0] & 0x1f;

        if (!hevc && type == 7 && end - (first - hdr) >= 4)
        {
            par->mfx.CodecProfile = first[1];
            par->mfx.CodecLevel = first[3];
        }
        if (hevc && type == 32)
        {
            /* general_tier_flag and general_level_idc: bytes 6 and 17 of the VPS without emulation prevention */
            uint8_t rbsp[18];
            size_t i, n = 0, len = end - (first - hdr);
            for (i = 0; i < len && n < sizeof(rbsp); i++)
            {
                if (i >= 2 && first[i] == 3 && !first[i - 1] && !first[i - 2]) continue;
                rbsp[n++] = first[i];
            }
            if (n == sizeof(rbsp))
                par->mfx.CodecLevel = rbsp[17] / 3 | ((rbsp[6] & 0x20) ? MFX_TIER_HEVC_HIGH : 0);
        }
        r = MFX_ERR_NONE;
        if (sp && type == (hevc ? 33 : 7)) r = copy_header(sp->SPSBuffer, &sp->SPSBufSize, hdr + start, end - start);
        if (sp && type == (hevc ? 34 : 8)) r = copy_header(sp->PPSBuffer, &sp->PPSBufSize, hdr + start, end - start);
        if (vp && hevc && type == 32) r = copy_header(vp->VPSBuffer, &vp->VPSBufSize, hdr + start, end - start);
        if (r) ret = r;
        pos = end;
    }
    if ((sp || vp) && !hdr_size) ret = MFX_ERR_UNSUPPORTED;
    TRACE("ENCODE_GetVideoParam -> %d (headers %zu bytes, sps %u pps %u vps %u, buffer %u KB)", ret, hdr_size,
          sp ? sp->SPSBufSize : 0, sp ? sp->PPSBufSize : 0, vp ? vp->VPSBufSize : 0, par->mfx.BufferSizeInKB);
    return ret;
}

mfxStatus MFXAPI MFXVideoENCODE_GetEncodeStat(mfxSession s, mfxEncodeStat *stat)
{
    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!stat) return MFX_ERR_NULL_PTR;
    memset(stat, 0, sizeof(*stat));
    stat->NumFrame = s->frames;
    stat->NumBit = s->bytes * 8;
    return MFX_ERR_NONE;
}

/* ---- frames --------------------------------------------------------------------------------- */

/* Takes finished packets, in order, into their tasks' bitstreams until task `seq` is done or `wait_ms` is over.
 * Called with the session lock held. */
static void collect(struct mfx_session *s, mfxU32 seq, mfxU32 wait_ms)
{
    mfxU32 waited = 0;

    while (s->next_out <= seq && s->next_out < s->next_seq)
    {
        struct task *t = &s->tasks[s->next_out % MAX_TASKS];
        uint8_t *buf;
        size_t len;
        int idr, r;

        if ((r = vaenc_receive(s->enc, &buf, &len, &idr)) == 0)
        {
            if (waited >= wait_ms) return;
            pthread_mutex_unlock(&s->lock);
            usleep(1000);
            pthread_mutex_lock(&s->lock);
            if (wait_ms != MFX_INFINITE) waited++;
            if (!s->enc) return;
            continue;
        }
        if (r < 0) t->status = MFX_ERR_DEVICE_FAILED;
        else
        {
            mfxBitstream *bs = t->bs;

            if (bs->MaxLength - bs->DataOffset - bs->DataLength < len) t->status = MFX_ERR_NOT_ENOUGH_BUFFER;
            else
            {
                memcpy(bs->Data + bs->DataOffset + bs->DataLength, buf, len);
                bs->DataLength += len;
                bs->TimeStamp = t->timestamp;
                bs->DecodeTimeStamp = t->timestamp;   /* no B frames: decode order is display order */
                bs->PicStruct = MFX_PICSTRUCT_PROGRESSIVE;
                bs->FrameType = idr ? MFX_FRAMETYPE_I | MFX_FRAMETYPE_IDR | MFX_FRAMETYPE_REF
                                    : MFX_FRAMETYPE_P | MFX_FRAMETYPE_REF;
                s->frames++;
                s->bytes += len;
            }
            vkenc_free_packet(buf);
        }
        t->done = 1;
        s->next_out++;
    }
}

void vkenc_free_packet(uint8_t *buf)
{
    free(buf);
}

mfxStatus MFXAPI MFXVideoENCODE_EncodeFrameAsync(mfxSession s, mfxEncodeCtrl *ctrl, mfxFrameSurface1 *surface,
                                                 mfxBitstream *bs, mfxSyncPoint *syncp)
{
    const uint8_t *y, *uv, *data;
    uint32_t pitch, row, h;
    struct task *t;
    mfxStatus ret = MFX_ERR_NONE;
    int r, force_idr;

    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!bs || !syncp) return MFX_ERR_NULL_PTR;
    *syncp = NULL;
    if (!s->enc) return MFX_ERR_NOT_INITIALIZED;
    if (!surface) return MFX_ERR_MORE_DATA;   /* nothing is held back: every frame already has its sync point */
    if (!surface->Data.Y || !surface->Data.UV)
    {
        INFO("EncodeFrameAsync: the surface has no system-memory planes (MemId %p)", surface->Data.MemId);
        return MFX_ERR_UNDEFINED_BEHAVIOR;
    }
    if (!bs->Data || bs->MaxLength <= bs->DataOffset + bs->DataLength) return MFX_ERR_NOT_ENOUGH_BUFFER;

    pthread_mutex_lock(&s->lock);
    t = &s->tasks[s->next_seq % MAX_TASKS];
    if (t->seq && !t->done) collect(s, t->seq, 0);
    if (t->seq && !t->done)
    {
        pthread_mutex_unlock(&s->lock);
        return MFX_WRN_DEVICE_BUSY;           /* MAX_TASKS frames in flight: sync some first */
    }

    pitch = (uint32_t)surface->Data.PitchHigh << 16 | surface->Data.PitchLow;
    h = s->vk.height;
    row = s->pitch_bytes;
    y = surface->Data.Y + (size_t)surface->Info.CropY * pitch + surface->Info.CropX * (row / s->vk.width);
    uv = surface->Data.UV + (size_t)(surface->Info.CropY / 2) * pitch + surface->Info.CropX * (row / s->vk.width);
    data = y;
    if (uv != y + (size_t)pitch * h)
    {
        /* the backend wants the chroma plane right after the luma rows it reads */
        uint32_t i;
        if (!s->scratch && !(s->scratch = malloc((size_t)row * h * 3 / 2 + row)))
        {
            pthread_mutex_unlock(&s->lock);
            return MFX_ERR_MEMORY_ALLOC;
        }
        for (i = 0; i < h; i++) memcpy(s->scratch + (size_t)i * row, y + (size_t)i * pitch, row);
        for (i = 0; i < (h + 1) / 2; i++) memcpy(s->scratch + (size_t)(h + i) * row, uv + (size_t)i * pitch, row);
        data = s->scratch;
        pitch = row;
    }
    force_idr = ctrl && (ctrl->FrameType & MFX_FRAMETYPE_IDR);
    while ((r = vaenc_submit(s->enc, data, pitch, force_idr)) == 1)
    {
        /* the encoder is full: take the oldest frame's output, then retry */
        if (s->next_out >= s->next_seq) { r = -1; break; }
        collect(s, s->next_out, 1000);
    }
    if (r < 0)
    {
        INFO("EncodeFrameAsync: the encoder refused frame %u", s->next_seq);
        ret = MFX_ERR_DEVICE_FAILED;
    }
    else
    {
        memset(t, 0, sizeof(*t));
        t->seq = s->next_seq++;
        t->bs = bs;
        t->timestamp = surface->Data.TimeStamp;
        *syncp = (mfxSyncPoint)(UINT_PTR)t->seq;
    }
    pthread_mutex_unlock(&s->lock);
    if (debug_on() && (s->next_seq <= 4 || !(s->next_seq % 100)))
        TRACE("EncodeFrameAsync frame %u pitch %u ts %llu -> %d", s->next_seq - 1, pitch,
              (unsigned long long)surface->Data.TimeStamp, ret);
    return ret;
}

mfxStatus MFXAPI MFXVideoCORE_SyncOperation(mfxSession s, mfxSyncPoint syncp, mfxU32 wait)
{
    mfxU32 seq = (mfxU32)(UINT_PTR)syncp;
    struct task *t;
    mfxStatus ret;

    if (!valid(s)) return MFX_ERR_INVALID_HANDLE;
    if (!seq) return MFX_ERR_NULL_PTR;
    pthread_mutex_lock(&s->lock);
    t = &s->tasks[seq % MAX_TASKS];
    if (!s->enc || t->seq != seq) ret = MFX_ERR_INVALID_HANDLE;
    else
    {
        if (!t->done) collect(s, seq, wait);
        if (!t->done) ret = MFX_WRN_IN_EXECUTION;
        else
        {
            ret = t->status;
            t->seq = 0;
        }
    }
    pthread_mutex_unlock(&s->lock);
    return ret;
}

/* ---- everything this runtime does not do ---------------------------------------------------- */
/* The dispatcher wants every entry point of the API version to exist; an application that calls one of these
 * gets the API's "not implemented" (decode and VPP are also absent from the implementation description). */

#define STUB(name, ret) mfxStatus MFXAPI name(void) { TRACE(#name ": not implemented"); return ret; }
STUB(MFXInit, MFX_ERR_UNSUPPORTED)
STUB(MFXInitEx, MFX_ERR_UNSUPPORTED)
STUB(MFXJoinSession, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXDisjoinSession, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXCloneSession, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXSetPriority, MFX_ERR_NONE)
STUB(MFXGetPriority, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXVideoDECODE_Query, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoDECODE_DecodeHeader, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoDECODE_QueryIOSurf, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoDECODE_Init, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoDECODE_Reset, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_Close, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_GetVideoParam, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_GetDecodeStat, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_SetSkipMode, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_GetPayload, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_DecodeFrameAsync, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoVPP_Query, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoVPP_QueryIOSurf, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoVPP_Init, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoVPP_Reset, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoVPP_Close, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoVPP_GetVideoParam, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoVPP_GetVPPStat, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoVPP_RunFrameVPPAsync, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoVPP_ProcessFrameAsync, MFX_ERR_NOT_INITIALIZED)
STUB(MFXMemory_GetSurfaceForVPP, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXMemory_GetSurfaceForVPPOut, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXMemory_GetSurfaceForEncode, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXMemory_GetSurfaceForDecode, MFX_ERR_NOT_IMPLEMENTED)
STUB(MFXVideoDECODE_VPP_Init, MFX_ERR_UNSUPPORTED)
STUB(MFXVideoDECODE_VPP_DecodeFrameAsync, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_VPP_Reset, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_VPP_GetChannelParam, MFX_ERR_NOT_INITIALIZED)
STUB(MFXVideoDECODE_VPP_Close, MFX_ERR_NOT_INITIALIZED)

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void *reserved)
{
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(instance);
    return TRUE;
}
