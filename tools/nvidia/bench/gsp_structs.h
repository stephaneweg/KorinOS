/* ---- les structures de RM 535.113.01, recopiées de nouveau : nvkm/subdev/gsp/rm/r535/nvrm/gsp.h (extraits des
 * en-têtes de NVIDIA, open-gpu-kernel-modules 535.113.01) ; mêmes noms, mêmes champs, même ordre. Les deux côtés
 * (le PC x86-64 et le RISC-V du GSP) ont l'alignement naturel : les tailles et décalages sont vérifiés plus bas. */
typedef u8 NvU8;
typedef u16 NvU16;
typedef u32 NvU32;
typedef u64 NvU64;
typedef NvU8 NvBool;
typedef NvU32 NvHandle;
typedef NvU64 NvLength;
typedef NvU64 RmPhysAddr;
typedef NvU32 NV_STATUS;
#define NV_DECLARE_ALIGNED(f, a) f __attribute__((__aligned__(a)))

typedef struct {
	NvU64 magic;	/* GSP_FW_WPR_META_MAGIC */
	NvU64 revision; /* GSP_FW_WPR_META_REVISION */
	NvU64 sysmemAddrOfRadix3Elf;
	NvU64 sizeOfRadix3Elf;
	NvU64 sysmemAddrOfBootloader;
	NvU64 sizeOfBootloader;
	NvU64 bootloaderCodeOffset;
	NvU64 bootloaderDataOffset;
	NvU64 bootloaderManifestOffset;
	union {
		struct {
			NvU64 sysmemAddrOfSignature;
			NvU64 sizeOfSignature;
		};
		struct {
			NvU32 gspFwHeapFreeListWprOffset;
			NvU32 unused0;
			NvU64 unused1;
		};
	};
	NvU64 gspFwRsvdStart;
	NvU64 nonWprHeapOffset;
	NvU64 nonWprHeapSize;
	NvU64 gspFwWprStart;
	NvU64 gspFwHeapOffset;
	NvU64 gspFwHeapSize;
	NvU64 gspFwOffset;
	NvU64 bootBinOffset;
	NvU64 frtsOffset;
	NvU64 frtsSize;
	NvU64 gspFwWprEnd;
	NvU64 fbSize;
	NvU64 vgaWorkspaceOffset;
	NvU64 vgaWorkspaceSize;
	NvU64 bootCount;
	union {
		struct {
			NvU64 partitionRpcAddr;
			NvU16 partitionRpcRequestOffset;
			NvU16 partitionRpcReplyOffset;
			NvU32 elfCodeOffset;
			NvU32 elfDataOffset;
			NvU32 elfCodeSize;
			NvU32 elfDataSize;
			NvU32 lsUcodeVersion;
		};
		struct {
			NvU32 partitionRpcPadding[4];
			NvU64 sysmemAddrOfCrashReportQueue;
			NvU32 sizeOfCrashReportQueue;
			NvU32 lsUcodeVersionPadding[1];
		};
	};
	NvU8 gspFwHeapVfPartitionCount;
	NvU8 padding[7];
	NvU64 verified; /* 0 : pas vérifié, 0xa0a0a0a0a0a0a0a0 : vérifié (par le booter) */
} GspFwWprMeta;

#define GSP_FW_WPR_META_MAGIC 0xdc3aae21371a60b3ULL
#define GSP_FW_WPR_META_REVISION 1

typedef struct {
	NvU32 version;	/* queue version */
	NvU32 size;	/* bytes, page aligned */
	NvU32 msgSize;	/* entry size, bytes */
	NvU32 msgCount; /* number of entries in queue */
	NvU32 writePtr; /* message id of next slot */
	NvU32 flags;	/* if set it means "i want to swap RX" */
	NvU32 rxHdrOff; /* Offset of msgqRxHeader from start of backing store */
	NvU32 entryOff; /* Offset of entries from start of backing store */
} msgqTxHeader;

typedef struct {
	NvU32 readPtr; /* message id of last message read */
} msgqRxHeader;

typedef struct {
	RmPhysAddr sharedMemPhysAddr;
	NvU32 pageTableEntryCount;
	NvLength cmdQueueOffset;
	NvLength statQueueOffset;
	NvLength locklessCmdQueueOffset;
	NvLength locklessStatQueueOffset;
} MESSAGE_QUEUE_INIT_ARGUMENTS;

typedef struct {
	NvU32 oldLevel;
	NvU32 flags;
	NvBool bInPMTransition;
} GSP_SR_INIT_ARGUMENTS;

typedef struct {
	MESSAGE_QUEUE_INIT_ARGUMENTS messageQueueInitArguments;
	GSP_SR_INIT_ARGUMENTS srInitArguments;
	NvU32 gpuInstance;
	struct {
		NvU64 pa;
		NvU64 size;
	} profilerArgs;
} GSP_ARGUMENTS_CACHED;

typedef NvU64 LibosAddress;

typedef struct {
	LibosAddress id8;  /* Id tag */
	LibosAddress pa;   /* Physical address */
	LibosAddress size; /* Size of memory area */
	NvU8 kind;	   /* LibosMemoryRegionKind */
	NvU8 loc;	   /* LibosMemoryRegionLoc */
} LibosMemoryRegionInitArgument;

#define LIBOS_MEMORY_REGION_CONTIGUOUS 1
#define LIBOS_MEMORY_REGION_LOC_SYSMEM 1

typedef struct {
	NvU32 version;
	NvU32 bootloaderOffset;
	NvU32 bootloaderSize;
	NvU32 bootloaderParamOffset;
	NvU32 bootloaderParamSize;
	NvU32 riscvElfOffset;
	NvU32 riscvElfSize;
	NvU32 appVersion;
	NvU32 manifestOffset;
	NvU32 manifestSize;
	NvU32 monitorDataOffset;
	NvU32 monitorDataSize;
	NvU32 monitorCodeOffset;
	NvU32 monitorCodeSize;
	NvU32 bIsMonitorEnabled;
	NvU32 swbromCodeOffset;
	NvU32 swbromCodeSize;
	NvU32 swbromDataOffset;
	NvU32 swbromDataSize;
	NvU32 fbReservedSize;
	NvU32 bSignedAsCode;
} RM_RISCV_UCODE_DESC;

typedef struct {
	NvU16 deviceID;
	NvU16 vendorID;
	NvU16 subdeviceID;
	NvU16 subvendorID;
	NvU8 revisionID;
} BUSINFO;

#define NV0073_CTRL_SYSTEM_ACPI_ID_MAP_MAX_DISPLAYS (16U)

typedef struct DOD_METHOD_DATA {
	NV_STATUS status;
	NvU32 acpiIdListLen;
	NvU32 acpiIdList[NV0073_CTRL_SYSTEM_ACPI_ID_MAP_MAX_DISPLAYS];
} DOD_METHOD_DATA;

typedef struct JT_METHOD_DATA {
	NV_STATUS status;
	NvU32 jtCaps;
	NvU16 jtRevId;
	NvBool bSBIOSCaps;
} JT_METHOD_DATA;

typedef struct MUX_METHOD_DATA_ELEMENT {
	NvU32 acpiId;
	NvU32 mode;
	NV_STATUS status;
} MUX_METHOD_DATA_ELEMENT;

typedef struct MUX_METHOD_DATA {
	NvU32 tableLen;
	MUX_METHOD_DATA_ELEMENT acpiIdMuxModeTable[NV0073_CTRL_SYSTEM_ACPI_ID_MAP_MAX_DISPLAYS];
	MUX_METHOD_DATA_ELEMENT acpiIdMuxPartTable[NV0073_CTRL_SYSTEM_ACPI_ID_MAP_MAX_DISPLAYS];
} MUX_METHOD_DATA;

typedef struct CAPS_METHOD_DATA {
	NV_STATUS status;
	NvU32 optimusCaps;
} CAPS_METHOD_DATA;

typedef struct ACPI_METHOD_DATA {
	NvBool bValid;
	DOD_METHOD_DATA dodMethodData;
	JT_METHOD_DATA jtMethodData;
	MUX_METHOD_DATA muxMethodData;
	CAPS_METHOD_DATA capsMethodData;
} ACPI_METHOD_DATA;

typedef struct GSP_VF_INFO {
	NvU32 totalVFs;
	NvU32 firstVFOffset;
	NvU64 FirstVFBar0Address;
	NvU64 FirstVFBar1Address;
	NvU64 FirstVFBar2Address;
	NvBool b64bitBar0;
	NvBool b64bitBar1;
	NvBool b64bitBar2;
} GSP_VF_INFO;

typedef struct GspSystemInfo {
	NvU64 gpuPhysAddr;
	NvU64 gpuPhysFbAddr;
	NvU64 gpuPhysInstAddr;
	NvU64 nvDomainBusDeviceFunc;
	NvU64 simAccessBufPhysAddr;
	NvU64 pcieAtomicsOpMask;
	NvU64 consoleMemSize;
	NvU64 maxUserVa;
	NvU32 pciConfigMirrorBase;
	NvU32 pciConfigMirrorSize;
	NvU8 oorArch;
	NvU64 clPdbProperties;
	NvU32 Chipset;
	NvBool bGpuBehindBridge;
	NvBool bMnocAvailable;
	NvBool bUpstreamL0sUnsupported;
	NvBool bUpstreamL1Unsupported;
	NvBool bUpstreamL1PorSupported;
	NvBool bUpstreamL1PorMobileOnly;
	NvU8 upstreamAddressValid;
	BUSINFO FHBBusInfo;
	BUSINFO chipsetIDInfo;
	ACPI_METHOD_DATA acpiMethodData;
	NvU32 hypervisorType;
	NvBool bIsPassthru;
	NvU64 sysTimerOffsetNs;
	GSP_VF_INFO gspVFInfo;
} GspSystemInfo;

typedef struct PACKED_REGISTRY_ENTRY {
	NvU32 nameOffset;
	NvU8 type;
	NvU32 data;
	NvU32 length;
} PACKED_REGISTRY_ENTRY;

typedef struct PACKED_REGISTRY_TABLE {
	NvU32 size;
	NvU32 numEntries;
	PACKED_REGISTRY_ENTRY entries[];
} PACKED_REGISTRY_TABLE;

typedef struct rpc_unloading_guest_driver_v1F_07 {
	NvBool bInPMTransition;
	NvBool bGc6Entering;
	NvU32 newLevel;
} rpc_unloading_guest_driver_v1F_07;

typedef struct rpc_os_error_log_v17_00 {
	NvU32 exceptType;
	NvU32 runlistId;
	NvU32 chid;
	char errString[0x100];
} rpc_os_error_log_v17_00;

typedef struct rpc_run_cpu_sequencer_v17_00 {
	NvU32 bufferSizeDWord;
	NvU32 cmdIndex;
	NvU32 regSaveArea[8];
	NvU32 commandBuffer[];
} rpc_run_cpu_sequencer_v17_00;

typedef enum GSP_SEQ_BUF_OPCODE {
	GSP_SEQ_BUF_OPCODE_REG_WRITE = 0,
	GSP_SEQ_BUF_OPCODE_REG_MODIFY,
	GSP_SEQ_BUF_OPCODE_REG_POLL,
	GSP_SEQ_BUF_OPCODE_DELAY_US,
	GSP_SEQ_BUF_OPCODE_REG_STORE,
	GSP_SEQ_BUF_OPCODE_CORE_RESET,
	GSP_SEQ_BUF_OPCODE_CORE_START,
	GSP_SEQ_BUF_OPCODE_CORE_WAIT_FOR_HALT,
	GSP_SEQ_BUF_OPCODE_CORE_RESUME,
} GSP_SEQ_BUF_OPCODE;

typedef struct {
	NvU32 addr;
	NvU32 val;
} GSP_SEQ_BUF_PAYLOAD_REG_WRITE;

typedef struct {
	NvU32 addr;
	NvU32 mask;
	NvU32 val;
} GSP_SEQ_BUF_PAYLOAD_REG_MODIFY;

typedef struct {
	NvU32 addr;
	NvU32 mask;
	NvU32 val;
	NvU32 timeout;
	NvU32 error;
} GSP_SEQ_BUF_PAYLOAD_REG_POLL;

typedef struct {
	NvU32 val;
} GSP_SEQ_BUF_PAYLOAD_DELAY_US;

typedef struct {
	NvU32 addr;
	NvU32 index;
} GSP_SEQ_BUF_PAYLOAD_REG_STORE;

typedef struct GSP_SEQUENCER_BUFFER_CMD {
	GSP_SEQ_BUF_OPCODE opCode;
	union {
		GSP_SEQ_BUF_PAYLOAD_REG_WRITE regWrite;
		GSP_SEQ_BUF_PAYLOAD_REG_MODIFY regModify;
		GSP_SEQ_BUF_PAYLOAD_REG_POLL regPoll;
		GSP_SEQ_BUF_PAYLOAD_DELAY_US delayUs;
		GSP_SEQ_BUF_PAYLOAD_REG_STORE regStore;
	} payload;
} GSP_SEQUENCER_BUFFER_CMD;

#define GSP_SEQUENCER_PAYLOAD_SIZE_DWORDS(opcode)                                                                     \
	((opcode == GSP_SEQ_BUF_OPCODE_REG_WRITE)    ? (sizeof(GSP_SEQ_BUF_PAYLOAD_REG_WRITE) / sizeof(NvU32))          \
	 : (opcode == GSP_SEQ_BUF_OPCODE_REG_MODIFY) ? (sizeof(GSP_SEQ_BUF_PAYLOAD_REG_MODIFY) / sizeof(NvU32))         \
	 : (opcode == GSP_SEQ_BUF_OPCODE_REG_POLL)   ? (sizeof(GSP_SEQ_BUF_PAYLOAD_REG_POLL) / sizeof(NvU32))           \
	 : (opcode == GSP_SEQ_BUF_OPCODE_DELAY_US)   ? (sizeof(GSP_SEQ_BUF_PAYLOAD_DELAY_US) / sizeof(NvU32))           \
	 : (opcode == GSP_SEQ_BUF_OPCODE_REG_STORE)  ? (sizeof(GSP_SEQ_BUF_PAYLOAD_REG_STORE) / sizeof(NvU32))          \
						     : 0)

/* GET_GSP_STATIC_INFO */
#define NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_MAX_ENTRIES 16U
#define NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_MEM_TYPES 17U

typedef NvBool NV2080_CTRL_CMD_FB_GET_FB_REGION_SURFACE_MEM_TYPE_FLAG[NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_MEM_TYPES];

typedef struct NV2080_CTRL_CMD_FB_GET_FB_REGION_FB_REGION_INFO {
	NV_DECLARE_ALIGNED(NvU64 base, 8);
	NV_DECLARE_ALIGNED(NvU64 limit, 8);
	NV_DECLARE_ALIGNED(NvU64 reserved, 8);
	NvU32 performance;
	NvBool supportCompressed;
	NvBool supportISO;
	NvBool bProtected;
	NV2080_CTRL_CMD_FB_GET_FB_REGION_SURFACE_MEM_TYPE_FLAG blackList;
} NV2080_CTRL_CMD_FB_GET_FB_REGION_FB_REGION_INFO;

typedef struct NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_PARAMS {
	NvU32 numFBRegions;
	NV_DECLARE_ALIGNED(NV2080_CTRL_CMD_FB_GET_FB_REGION_FB_REGION_INFO
			   fbRegion[NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_MAX_ENTRIES], 8);
} NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_PARAMS;

#define NV0080_CTRL_GR_CAPS_TBL_SIZE 23
#define NV2080_GPU_MAX_GID_LENGTH (0x000000100ULL)

typedef struct NV2080_CTRL_GPU_GET_GID_INFO_PARAMS {
	NvU32 index;
	NvU32 flags;
	NvU32 length;
	NvU8 data[NV2080_GPU_MAX_GID_LENGTH];
} NV2080_CTRL_GPU_GET_GID_INFO_PARAMS;

typedef struct NV2080_CTRL_GPU_GET_FERMI_GPC_INFO_PARAMS {
	NvU32 gpcMask;
} NV2080_CTRL_GPU_GET_FERMI_GPC_INFO_PARAMS;

typedef struct NV2080_CTRL_GPU_GET_FERMI_TPC_INFO_PARAMS {
	NvU32 gpcId;
	NvU32 tpcMask;
} NV2080_CTRL_GPU_GET_FERMI_TPC_INFO_PARAMS;

typedef struct NV2080_CTRL_GPU_GET_FERMI_ZCULL_INFO_PARAMS {
	NvU32 gpcId;
	NvU32 zcullMask;
} NV2080_CTRL_GPU_GET_FERMI_ZCULL_INFO_PARAMS;

typedef struct NV2080_CTRL_BIOS_GET_SKU_INFO_PARAMS {
	NvU32 BoardID;
	char chipSKU[4];
	char chipSKUMod[2];
	char project[5];
	char projectSKU[5];
	char CDP[6];
	char projectSKUMod[2];
	NvU32 businessCycle;
} NV2080_CTRL_BIOS_GET_SKU_INFO_PARAMS;

typedef enum { COMPUTE_BRANDING_TYPE_NONE, COMPUTE_BRANDING_TYPE_TESLA } COMPUTE_BRANDING_TYPE;

#define MAX_GPC_COUNT 32

typedef struct NV0080_CTRL_GPU_GET_SRIOV_CAPS_PARAMS {
	NvU32 totalVFs;
	NvU32 firstVfOffset;
	NvU32 vfFeatureMask;
	NV_DECLARE_ALIGNED(NvU64 FirstVFBar0Address, 8);
	NV_DECLARE_ALIGNED(NvU64 FirstVFBar1Address, 8);
	NV_DECLARE_ALIGNED(NvU64 FirstVFBar2Address, 8);
	NV_DECLARE_ALIGNED(NvU64 bar0Size, 8);
	NV_DECLARE_ALIGNED(NvU64 bar1Size, 8);
	NV_DECLARE_ALIGNED(NvU64 bar2Size, 8);
	NvBool b64bitBar0;
	NvBool b64bitBar1;
	NvBool b64bitBar2;
	NvBool bSriovEnabled;
	NvBool bSriovHeavyEnabled;
	NvBool bEmulateVFBar0TlbInvalidationRegister;
	NvBool bClientRmAllocatedCtxBuffer;
} NV0080_CTRL_GPU_GET_SRIOV_CAPS_PARAMS;

/* RM_ENGINE_TYPE_LAST = 0x3e (nvrm/engine.h) */
#define NVGPU_ENGINE_CAPS_MASK_BITS 32
#define NVGPU_ENGINE_CAPS_MASK_ARRAY_MAX ((0x3e - 1) / NVGPU_ENGINE_CAPS_MASK_BITS + 1)

typedef struct GspSMInfo_t {
	NvU32 version;
	NvU32 regBankCount;
	NvU32 regBankRegCount;
	NvU32 maxWarpsPerSM;
	NvU32 maxThreadsPerWarp;
	NvU32 geomGsObufEntries;
	NvU32 geomXbufEntries;
	NvU32 maxSPPerSM;
	NvU32 rtCoreCount;
} GspSMInfo;

/* NV2080_CTRL_CMD_GR_CTXSW_PREEMPTION_BIND_BUFFERS_CONTEXT_POOL */
#define GR_CTXSW_PREEMPTION_BIND_BUFFERS_CONTEXT_POOL 5
#define NV2080_GPU_MAX_NAME_STRING_LENGTH (0x0000040U)

typedef struct VIRTUAL_DISPLAY_GET_NUM_HEADS_PARAMS {
	NvU32 numHeads;
	NvU32 maxNumHeads;
} VIRTUAL_DISPLAY_GET_NUM_HEADS_PARAMS;

typedef struct VIRTUAL_DISPLAY_GET_MAX_RESOLUTION_PARAMS {
	NvU32 headIndex;
	NvU32 maxHResolution;
	NvU32 maxVResolution;
} VIRTUAL_DISPLAY_GET_MAX_RESOLUTION_PARAMS;

typedef struct GspStaticConfigInfo_t {
	NvU8 grCapsBits[NV0080_CTRL_GR_CAPS_TBL_SIZE];
	NV2080_CTRL_GPU_GET_GID_INFO_PARAMS gidInfo;
	NV2080_CTRL_GPU_GET_FERMI_GPC_INFO_PARAMS gpcInfo;
	NV2080_CTRL_GPU_GET_FERMI_TPC_INFO_PARAMS tpcInfo[MAX_GPC_COUNT];
	NV2080_CTRL_GPU_GET_FERMI_ZCULL_INFO_PARAMS zcullInfo[MAX_GPC_COUNT];
	NV2080_CTRL_BIOS_GET_SKU_INFO_PARAMS SKUInfo;
	NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_PARAMS fbRegionInfoParams;
	COMPUTE_BRANDING_TYPE computeBranding;
	NV0080_CTRL_GPU_GET_SRIOV_CAPS_PARAMS sriovCaps;
	NvU32 sriovMaxGfid;
	NvU32 engineCaps[NVGPU_ENGINE_CAPS_MASK_ARRAY_MAX];
	GspSMInfo SM_info;
	NvBool poisonFuseEnabled;
	NvU64 fb_length;
	NvU32 fbio_mask;
	NvU32 fb_bus_width;
	NvU32 fb_ram_type;
	NvU32 fbp_mask;
	NvU32 l2_cache_size;
	NvU32 gfxpBufferSize[GR_CTXSW_PREEMPTION_BIND_BUFFERS_CONTEXT_POOL];
	NvU32 gfxpBufferAlignment[GR_CTXSW_PREEMPTION_BIND_BUFFERS_CONTEXT_POOL];
	NvU8 gpuNameString[NV2080_GPU_MAX_NAME_STRING_LENGTH];
	NvU8 gpuShortNameString[NV2080_GPU_MAX_NAME_STRING_LENGTH];
	NvU16 gpuNameString_Unicode[NV2080_GPU_MAX_NAME_STRING_LENGTH];
	NvBool bGpuInternalSku;
	NvBool bIsQuadroGeneric;
	NvBool bIsQuadroAd;
	NvBool bIsNvidiaNvs;
	NvBool bIsVgx;
	NvBool bGeforceSmb;
	NvBool bIsTitan;
	NvBool bIsTesla;
	NvBool bIsMobile;
	NvBool bIsGc6Rtd3Allowed;
	NvBool bIsGcOffRtd3Allowed;
	NvBool bIsGcoffLegacyAllowed;
	NvU64 bar1PdeBase;
	NvU64 bar2PdeBase;
	NvBool bVbiosValid;
	NvU32 vbiosSubVendor;
	NvU32 vbiosSubDevice;
	NvBool bPageRetirementSupported;
	NvBool bSplitVasBetweenServerClientRm;
	NvBool bClRootportNeedsNosnoopWAR;
	VIRTUAL_DISPLAY_GET_NUM_HEADS_PARAMS displaylessMaxHeads;
	VIRTUAL_DISPLAY_GET_MAX_RESOLUTION_PARAMS displaylessMaxResolution;
	NvU64 displaylessMaxPixels;
	NvHandle hInternalClient;
	NvHandle hInternalDevice;
	NvHandle hInternalSubdevice;
	NvBool bSelfHostedMode;
	NvBool bAtsSupported;
	NvBool bIsGpuUefi;
} GspStaticConfigInfo;

/* l'élément d'une file (GSP_MSG_QUEUE_ELEMENT) et l'en-tête d'un RPC (rpc_message_header_v03_00), sans leurs
 * tableaux de fin */
typedef struct rpc_message_header_v03_00 {
	NvU32 header_version;
	NvU32 signature;
	NvU32 length;
	NvU32 function;
	NvU32 rpc_result;
	NvU32 rpc_result_private;
	NvU32 sequence;
	union {
		NvU32 spare;
		NvU32 cpuRmGfid;
	} u;
} rpc_message_header_v03_00;

typedef struct GSP_MSG_QUEUE_ELEMENT {
	NvU8 authTagBuffer[16];
	NvU8 aadBuffer[16];
	NvU32 checkSum;
	NvU32 seqNum;
	NvU32 elemCount;
	NV_DECLARE_ALIGNED(rpc_message_header_v03_00 rpc, 8);
} GSP_MSG_QUEUE_ELEMENT;

#define GSP_FW_HEAP_PARAM_SIZE_PER_GB_FB (96 << 10)
#define GSP_FW_HEAP_PARAM_CLIENT_ALLOC_SIZE ((48 << 10) * 2048)
#define GSP_FW_HEAP_PARAM_OS_SIZE_LIBOS2 (0 << 20)
#define GSP_FW_HEAP_PARAM_BASE_RM_SIZE_TU10X (8 << 20)
#define GSP_FW_HEAP_SIZE_OVERRIDE_LIBOS2_MIN_MB (64u)
