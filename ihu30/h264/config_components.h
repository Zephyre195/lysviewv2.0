/* config_components.h - what configure writes, for the H.264 decoder alone: the settings that are on. Anything else is 0 to FFmpeg. */
#ifndef FFMPEG_CONFIG_COMPONENTS_H
#define FFMPEG_CONFIG_COMPONENTS_H
#define CONFIG_H264_DECODER 1
#define CONFIG_H264CHROMA 1
#define CONFIG_H264DSP 1
#define CONFIG_H264PARSE 1
#define CONFIG_H264PRED 1
#define CONFIG_H264QPEL 1
#define CONFIG_CABAC 1
#define CONFIG_GOLOMB 1
#define CONFIG_STARTCODE 1
#define CONFIG_VIDEODSP 1
#define CONFIG_H264_SEI 0     /* SEI is parsed by nothing here: h264.c has stubs for the functions it would have called */
/* what the decoder asks about, and this build does not have */
#define CONFIG_H264_VULKAN_HWACCEL 0
#define CONFIG_H264_VIDEOTOOLBOX_HWACCEL 0
#define CONFIG_H264_VAAPI_HWACCEL 0
#define CONFIG_H264_VDPAU_HWACCEL 0
#define CONFIG_H264_NVDEC_HWACCEL 0
#define CONFIG_H264_DXVA2_HWACCEL 0
#define CONFIG_H264_D3D12VA_HWACCEL 0
#define CONFIG_H264_D3D11VA_HWACCEL 0
#define CONFIG_H264_D3D11VA2_HWACCEL 0
#define CONFIG_MPEGVIDEODEC 0
#define CONFIG_RV40_DECODER 0
#define CONFIG_VC1DSP 0
#define CONFIG_LCMS2 0
#define CONFIG_SHARED 0
#endif /* FFMPEG_CONFIG_COMPONENTS_H */
