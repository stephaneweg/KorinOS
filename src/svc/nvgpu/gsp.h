/* gsp.h - inclus par nvgpu.c après frts.h (ses registres, open_gpu, les falcons, FWSEC) : l'étape 2b de
 * docs/etude/NVIDIA-T1200.md, « nvgpu gsp » : démarrer GSP-RM (le micrologiciel 535.113.01 de NVIDIA, sur le cœur
 * RISC-V du falcon GSP), lui demander ses informations statiques, puis l'arrêter proprement. Ligne à ligne d'après
 * nouveau (Linux, drivers/gpu/drm/nouveau/nvkm), pour un TU117 avec la version r535 :
 *	subdev/gsp/tu102.c, tu116.c   tu102_gsp_oneinit (disposition de la VRAM), _wpr_meta_init, _wpr_heap_size,
 *	                              _booter_ctor, _init, _fini, _reset, _booter_load / _unload
 *	subdev/gsp/rm/r535/gsp.c      r535_gsp_oneinit, _elf_section, nvkm_gsp_radix3_sg, _rm_boot_ctor, _libos_init,
 *	                              _shared_init, _set_rmargs, _set_system_info, _rpc_set_registry, _init,
 *	                              _msg_run_cpu_sequencer, _msg_os_error_log, _get_static_info, _fini,
 *	                              _rpc_unloading_guest_driver
 *	subdev/gsp/rm/r535/rpc.c      r535_gsp_cmdq_push, _msgq_wait / _recv / _recv_one_elem, _msg_recv, _rpc_get /
 *	                              _push / _send (la file de commandes et la file de messages)
 *	subdev/gsp/rm/r535/rm.c       r535_rm_tu102 : r535_wpr_libos2 (le tas de WPR2)
 *	subdev/gsp/rm/r535/nvrm/      les structures et numéros de RM 535.113.01 (tailles vérifiées par _Static_assert)
 *	falcon/fw.c, gm200.c, v1.c    nvkm_falcon_fw_sign / _patch / _boot, gm200_flcn_fw_load / _boot / _signature,
 *	                              nvkm_falcon_v1_start
 *	engine/sec2/tu102.c           le falcon SEC2 (0x840000, registre de débogage 0x408)
 *	subdev/pci/gp100.c            le reflet de la configuration PCI dans la BAR0 (0x088000, 0x1000 octets)
 *
 * Le chemin : FWSEC-FRTS pose WPR2 (comme « nvgpu frts ») ; le falcon GSP est remis à zéro (il repart en RISC-V) ;
 * booter_load, signé par NVIDIA, tourne sur SEC2 : il lit GspFwWprMeta (en mémoire du PC, par DMA), copie dans WPR2
 * l'image de GSP-RM (par sa table radix3) et son chargeur, et lance le RISC-V. GSP-RM lit alors ses arguments
 * (libos : journaux, RMARGS -> les deux files en mémoire partagée), traite les deux RPC mis en file avant (le
 * système, le registre), peut demander au pilote des écritures de registres (le séquenceur), et envoie
 * GSP_INIT_DONE. L'arrêt : UNLOADING_GUEST_DRIVER, remise à zéro du GSP, FWSEC-SB, booter_unload (WPR2 levé).
 *
 * Toute la mémoire que voient le GSP et SEC2 vient de SYS_DMA_ALLOC (contiguë, adresse de bus = physique : pas
 * d'IOMMU). Elle est rendue à la fin du process : avant de finir, le GSP est donc TOUJOURS arrêté (remise à zéro
 * du falcon) s'il a pu être lancé. Les micrologiciels (linux-firmware) : /lib/firmware/nvidia/tu116/gsp/. */

#define GSP_FW_DIR "/lib/firmware/nvidia/tu116/gsp/"
#define FW_GSP GSP_FW_DIR "gsp-535.113.01.bin"
#define FW_BOOTLOADER GSP_FW_DIR "bootloader-535.113.01.bin"
#define FW_BOOTER_LOAD GSP_FW_DIR "booter_load-535.113.01.bin"
#define FW_BOOTER_UNLOAD GSP_FW_DIR "booter_unload-535.113.01.bin"
#define GSP_SIG_SECTION ".fwsignature_tu11x" /* tu116_gsp.sig_section (le TU117 prend le TU116) */
#define GSP_LOG_FILE "/home/public/nvgpu-gsp.log"

#define GSP_PAGE_SHIFT 12
#define GSP_PAGE_SIZE 0x1000u
#define GALIGN(x, a) (((x) + (a) - 1) & ~((u64)(a) - 1))
#define GALIGN_DOWN(x, a) ((x) & ~((u64)(a) - 1))
#define GDIV_UP(x, d) (((x) + (d) - 1) / (d))

/* registres de plus */
#define FLCN_CPUCTL_ALIAS 0x130
#define FLCN_DEBUG_SEC2 0x408	   /* tu102_sec2_flcn.debug : bit 20, falcon en mode débogage */
#define GSP_QUEUE_HEAD0 0xc00	   /* r535_gsp_cmdq_push : écrire 0 prévient GSP-RM */
#define NV_FWSEC_SB_ERR 0x001454   /* 0x001400 + 0x15 * 4 : l'erreur de FWSEC-SB dans les 16 bits du bas */
#define NV_SEC2_RESUME_DONE 0x1180f8 /* bit 26 : SEC2 a fini (séquenceur, CORE_RESUME) */

/* nvrm/rpcfn.h et msgfn.h (r535) : les numéros des fonctions et des événements */
#define NV_VGPU_MSG_FUNCTION_FREE 10
#define NV_VGPU_MSG_FUNCTION_UNLOADING_GUEST_DRIVER 47
#define NV_VGPU_MSG_FUNCTION_GSP_RM_CONTROL 76
#define NV_VGPU_MSG_FUNCTION_GSP_RM_ALLOC 103
#define NV_VGPU_MSG_FUNCTION_GET_GSP_STATIC_INFO 65
#define NV_VGPU_MSG_FUNCTION_CONTINUATION_RECORD 71
#define NV_VGPU_MSG_FUNCTION_GSP_SET_SYSTEM_INFO 72
#define NV_VGPU_MSG_FUNCTION_SET_REGISTRY 73
#define NV_VGPU_MSG_EVENT_FIRST_EVENT 0x1000
#define NV_VGPU_MSG_EVENT_GSP_INIT_DONE 0x1001
#define NV_VGPU_MSG_EVENT_GSP_RUN_CPU_SEQUENCER 0x1002
#define NV_VGPU_MSG_EVENT_POST_EVENT 0x1003
#define NV_VGPU_MSG_EVENT_RC_TRIGGERED 0x1004
#define NV_VGPU_MSG_EVENT_MMU_FAULT_QUEUED 0x1005
#define NV_VGPU_MSG_EVENT_OS_ERROR_LOG 0x1006
#define NV_VGPU_MSG_EVENT_UCODE_LIBOS_PRINT 0x100c
#define NV_VGPU_MSG_EVENT_NUM_EVENTS 0x101f
#define NV2080_CTRL_GPU_SET_POWER_STATE_GPU_LEVEL_0 0u
#define NV_GSP_MSG_EVENT_UCODE_LIBOS_CLASS_PMU 0xf3d722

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

/* les événements de la file de messages que « copy » peut recevoir (nvrm/fifo.h, nvrm/event.h) */
typedef struct rpc_rc_triggered_v17_02 {
	NvU32 nv2080EngineType;
	NvU32 chid;
	NvU32 exceptType;
	NvU32 scope;
	NvU16 partitionAttributionId;
} rpc_rc_triggered_v17_02;

typedef struct rpc_post_event_v17_00 {
	NvHandle hClient;
	NvHandle hEvent;
	NvU32 notifyIndex;
	NvU32 data;
	NvU16 info16;
	NvU32 status;
	NvU32 eventDataSize;
	NvBool bNotifyList;
	NvU8 eventData[];
} rpc_post_event_v17_00;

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

/* les tailles et décalages, tels que les donnent les en-têtes de nouveau (r535/nvrm/gsp.h, compilés pour x86-64) ;
 * NVRM_ASSERT : une ligne à recompiler telle quelle contre ces en-têtes pour vérifier la copie */
#define NVRM_ASSERT(c) _Static_assert(c, #c)
NVRM_ASSERT(sizeof(GspFwWprMeta) == 256);
NVRM_ASSERT(offsetof(GspFwWprMeta, sysmemAddrOfSignature) == 72);
NVRM_ASSERT(offsetof(GspFwWprMeta, gspFwRsvdStart) == 88);
NVRM_ASSERT(offsetof(GspFwWprMeta, gspFwWprEnd) == 168);
NVRM_ASSERT(offsetof(GspFwWprMeta, bootCount) == 200);
NVRM_ASSERT(offsetof(GspFwWprMeta, partitionRpcAddr) == 208);
NVRM_ASSERT(offsetof(GspFwWprMeta, lsUcodeVersion) == 236);
NVRM_ASSERT(offsetof(GspFwWprMeta, gspFwHeapVfPartitionCount) == 240);
NVRM_ASSERT(offsetof(GspFwWprMeta, verified) == 248);
NVRM_ASSERT(sizeof(msgqTxHeader) == 32);
NVRM_ASSERT(sizeof(msgqRxHeader) == 4);
NVRM_ASSERT(sizeof(MESSAGE_QUEUE_INIT_ARGUMENTS) == 48);
NVRM_ASSERT(offsetof(MESSAGE_QUEUE_INIT_ARGUMENTS, cmdQueueOffset) == 16);
NVRM_ASSERT(sizeof(GSP_SR_INIT_ARGUMENTS) == 12);
NVRM_ASSERT(sizeof(GSP_ARGUMENTS_CACHED) == 80);
NVRM_ASSERT(offsetof(GSP_ARGUMENTS_CACHED, srInitArguments) == 48);
NVRM_ASSERT(offsetof(GSP_ARGUMENTS_CACHED, gpuInstance) == 60);
NVRM_ASSERT(offsetof(GSP_ARGUMENTS_CACHED, profilerArgs) == 64);
NVRM_ASSERT(sizeof(LibosMemoryRegionInitArgument) == 32);
NVRM_ASSERT(offsetof(LibosMemoryRegionInitArgument, kind) == 24);
NVRM_ASSERT(sizeof(RM_RISCV_UCODE_DESC) == 84);
NVRM_ASSERT(offsetof(RM_RISCV_UCODE_DESC, appVersion) == 28);
NVRM_ASSERT(offsetof(RM_RISCV_UCODE_DESC, manifestOffset) == 32);
NVRM_ASSERT(offsetof(RM_RISCV_UCODE_DESC, monitorDataOffset) == 40);
NVRM_ASSERT(offsetof(RM_RISCV_UCODE_DESC, monitorCodeOffset) == 48);
NVRM_ASSERT(sizeof(BUSINFO) == 10);
NVRM_ASSERT(sizeof(ACPI_METHOD_DATA) == 484);
NVRM_ASSERT(sizeof(GSP_VF_INFO) == 40);
NVRM_ASSERT(sizeof(GspSystemInfo) == 664);
NVRM_ASSERT(offsetof(GspSystemInfo, maxUserVa) == 56);
NVRM_ASSERT(offsetof(GspSystemInfo, pciConfigMirrorBase) == 64);
NVRM_ASSERT(offsetof(GspSystemInfo, oorArch) == 72);
NVRM_ASSERT(offsetof(GspSystemInfo, clPdbProperties) == 80);
NVRM_ASSERT(offsetof(GspSystemInfo, Chipset) == 88);
NVRM_ASSERT(offsetof(GspSystemInfo, FHBBusInfo) == 100);
NVRM_ASSERT(offsetof(GspSystemInfo, acpiMethodData) == 120);
NVRM_ASSERT(offsetof(GspSystemInfo, hypervisorType) == 604);
NVRM_ASSERT(offsetof(GspSystemInfo, sysTimerOffsetNs) == 616);
NVRM_ASSERT(offsetof(GspSystemInfo, gspVFInfo) == 624);
NVRM_ASSERT(sizeof(PACKED_REGISTRY_ENTRY) == 16);
NVRM_ASSERT(sizeof(PACKED_REGISTRY_TABLE) == 8);
NVRM_ASSERT(sizeof(rpc_unloading_guest_driver_v1F_07) == 8);
NVRM_ASSERT(offsetof(rpc_unloading_guest_driver_v1F_07, newLevel) == 4);
NVRM_ASSERT(sizeof(rpc_os_error_log_v17_00) == 268);
NVRM_ASSERT(sizeof(rpc_rc_triggered_v17_02) == 20);
NVRM_ASSERT(offsetof(rpc_rc_triggered_v17_02, partitionAttributionId) == 16);
NVRM_ASSERT(sizeof(rpc_post_event_v17_00) == 32);
NVRM_ASSERT(offsetof(rpc_post_event_v17_00, status) == 20);
NVRM_ASSERT(offsetof(rpc_post_event_v17_00, eventData) == 29);
NVRM_ASSERT(sizeof(rpc_run_cpu_sequencer_v17_00) == 40);
NVRM_ASSERT(offsetof(rpc_run_cpu_sequencer_v17_00, commandBuffer) == 40);
NVRM_ASSERT(sizeof(GSP_SEQUENCER_BUFFER_CMD) == 24);
NVRM_ASSERT(sizeof(NV2080_CTRL_CMD_FB_GET_FB_REGION_FB_REGION_INFO) == 48);
NVRM_ASSERT(sizeof(NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_PARAMS) == 776);
NVRM_ASSERT(sizeof(GspStaticConfigInfo) == 2168);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, gidInfo) == 24);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, gpcInfo) == 292);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, tpcInfo) == 296);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, SKUInfo) == 808);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, fbRegionInfoParams) == 840);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, computeBranding) == 1616);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, sriovCaps) == 1624);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, engineCaps) == 1700);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, SM_info) == 1708);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, fb_length) == 1752);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, l2_cache_size) == 1776);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, gpuNameString) == 1820);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, bIsMobile) == 2084);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, bar1PdeBase) == 2088);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, bar2PdeBase) == 2096);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, vbiosSubVendor) == 2108);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, displaylessMaxPixels) == 2144);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, hInternalClient) == 2152);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, hInternalSubdevice) == 2160);
NVRM_ASSERT(offsetof(GspStaticConfigInfo, bIsGpuUefi) == 2166);
NVRM_ASSERT(sizeof(rpc_message_header_v03_00) == 32);
NVRM_ASSERT(offsetof(GSP_MSG_QUEUE_ELEMENT, rpc) == 48);

/* ---- rpc.c : l'élément d'une file et l'en-tête d'un RPC, comme nouveau les écrit */
struct r535_gsp_msg {
	u8 auth_tag_buffer[16];
	u8 aad_buffer[16];
	u32 checksum;
	u32 sequence;
	u32 elem_count;
	u32 pad;
	u8 data[];
};

struct nvfw_gsp_rpc {
	u32 header_version;
	u32 signature;
	u32 length;
	u32 function;
	u32 rpc_result;
	u32 rpc_result_private;
	u32 sequence;
	u32 spare;
	u8 data[];
};

#define GSP_MSG_HDR_SIZE ((u32)sizeof(struct r535_gsp_msg))
#define GSP_MSG_MIN_SIZE GSP_PAGE_SIZE
#define GSP_MSG_MAX_SIZE (GSP_MSG_MIN_SIZE * 16)
_Static_assert(sizeof(struct r535_gsp_msg) == offsetof(GSP_MSG_QUEUE_ELEMENT, rpc), "en-tête d'élément");
_Static_assert(sizeof(struct nvfw_gsp_rpc) == sizeof(rpc_message_header_v03_00), "en-tête de RPC");
_Static_assert(offsetof(struct nvfw_gsp_rpc, function) == offsetof(rpc_message_header_v03_00, function), "fn");
_Static_assert(offsetof(struct r535_gsp_msg, elem_count) == offsetof(GSP_MSG_QUEUE_ELEMENT, elemCount), "compte");

static u64 get64(const u8 *p) { return get32(p) | (u64)get32(p + 4) << 32; }
static u16 get16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 umin(u32 a, u32 b) { return a < b ? a : b; }

/* ---- le déroulement : des étapes numérotées (le verdict dit la première qui a échoué) */
static int gstep;
static char gstage[128], gfail[320];

static void step(const char *title)
{
	gstep++;
	snprintf(gstage, sizeof gstage, "%d (%s)", gstep, title);
	slog("== %02d. %s\n", gstep, title);
}

/* la première étape qui échoue (les suivantes, à l'arrêt, ne la remplacent pas) -> -1 */
static int fail(const char *why)
{
	if (!gfail[0])
		snprintf(gfail, sizeof gfail, "%s : %s", gstage, why);
	slog("   ÉCHEC : %s\n", why);
	return -1;
}

/* ---- la mémoire DMA (nvkm_gsp_mem) : contiguë, à zéro, adresse de bus = adresse physique */
struct gmem {
	u8 *data;
	u64 addr;
	u64 size; /* comme nvkm_gsp_mem.size : la taille demandée */
};

static int gmem_ctor(struct gmem *m, u64 size, const char *what)
{
	long ph = 0;
	long va = korin_sys2(SYS_DMA_ALLOC, (long)size, &ph);
	if (va < 0) {
		slog("   mémoire DMA pour %s (%lu octets) refusée (%ld)\n", what, (unsigned long)size, va);
		return -1;
	}
	if (ph & 0xfff) {
		slog("   mémoire DMA pour %s à %lx : pas alignée sur 4 Ko, arrêt\n", what, (unsigned long)ph);
		return -1;
	}
	m->data = (u8 *)va;
	m->addr = (u64)ph;
	m->size = size;
	memset(m->data, 0, size);
	slog("   DMA %-12s %9lu octets à %010lx\n", what, (unsigned long)size, (unsigned long)m->addr);
	return 0;
}

/* ---- l'état des falcons, des files et des journaux, pour le journal */
static struct gmem g_fw, g_lvl0, g_lvl1, g_lvl2, g_sig, g_boot, g_meta, g_libos, g_loginit, g_logintr, g_logrm,
	g_rmargs, g_shm;
static u64 g_fw_len; /* la taille de .fwimage (gsp->fw.len) */
static u32 boot_code_offset, boot_data_offset, boot_manifest_offset, boot_app_version;
static u8 *cmdq_ptr, *msgq_ptr; /* gsp->shm.cmdq.ptr, gsp->shm.msgq.ptr */
static u32 shm_ptes_nr, shm_ptes_size;
static struct {
	volatile u32 *wptr, *rptr;
	u32 cnt, seq;
} cmdq;
static struct {
	volatile u32 *wptr, *rptr;
	u32 cnt;
} msgq;
static u32 rpc_seq;
/* le service (svc.h) une fois prêt : les RPC ordinaires ne vont plus au journal (sauf -v), seulement les
 * erreurs et les événements */
static int rpc_quiet;

static void show_falcons(const char *when)
{
	slog("   %s : GSP CPUCTL %08x boîtes %08x %08x OS %08x RISC-V %08x ; SEC2 CPUCTL %08x boîtes %08x %08x ; "
	     "WPR2 %08x .. %08x\n", when, frd(FLCN_CPUCTL), frd(FLCN_MAILBOX0), frd(FLCN_MAILBOX1), frd(FLCN_OS),
	     frd(FLCN_RISCV_ACTIVE), xrd(FALCON_SEC2, FLCN_CPUCTL), xrd(FALCON_SEC2, FLCN_MAILBOX0),
	     xrd(FALCON_SEC2, FLCN_MAILBOX1), rd(NV_WPR2_LO), rd(NV_WPR2_HI));
}

static u64 log_put(const struct gmem *m)
{
	return m->data ? *(volatile u64 *)m->data : 0;
}

static void show_queues(const char *when)
{
	if (!cmdq_ptr)
		return;
	slog("   %s : cmdq écriture %u, lecture (GSP) %u ; msgq écriture (GSP) %u, lecture %u ; put LOGINIT %lu, "
	     "LOGINTR %lu, LOGRM %lu\n", when, *cmdq.wptr, *cmdq.rptr, *msgq.wptr, *msgq.rptr,
	     (unsigned long)log_put(&g_loginit), (unsigned long)log_put(&g_logintr), (unsigned long)log_put(&g_logrm));
}

static void hexdump(const char *what, const u8 *p, u32 len, u32 base)
{
	for (u32 o = 0; o < len; o += 16) {
		char line[100];
		int n = snprintf(line, sizeof line, "   %s +%03x :", what, base + o);
		for (u32 k = 0; k < 16 && o + k < len; k++)
			n += snprintf(line + n, sizeof line - n, " %02x", p[o + k]);
		slog("%s\n", line);
	}
}

static void save_file(const char *path, const void *data, u64 len)
{
	long fd = sys_open(path, O_WRITE | O_CREATE | O_TRUNC);
	if (fd < 0) {
		slog("   %s : écriture impossible (%ld)\n", path, fd);
		return;
	}
	long w = sys_write(fd, data, len);
	sys_close(fd);
	slog("   copié : %s (%ld octets)\n", path, w);
}

/* en cas d'échec : les pointeurs « put » des journaux de libos (le mot 0 de chacun), les 256 premiers octets de
 * LOGINIT, et les trois journaux copiés dans /home/public (à décoder hors ligne, avec les chaînes de l'ELF) */
static void dump_logs(void)
{
	if (!g_loginit.data)
		return;
	slog("   journaux de libos : put LOGINIT %lu, LOGINTR %lu, LOGRM %lu (0 : jamais écrit)\n",
	     (unsigned long)log_put(&g_loginit), (unsigned long)log_put(&g_logintr), (unsigned long)log_put(&g_logrm));
	hexdump("LOGINIT", g_loginit.data, 256, 0);
	if (log_put(&g_loginit))
		save_file("/home/public/nvgpu-gsp-loginit.bin", g_loginit.data, g_loginit.size);
	if (log_put(&g_logintr))
		save_file("/home/public/nvgpu-gsp-logintr.bin", g_logintr.data, g_logintr.size);
	if (log_put(&g_logrm))
		save_file("/home/public/nvgpu-gsp-logrm.bin", g_logrm.data, g_logrm.size);
}

/* ---- les fichiers des micrologiciels */
static long read_full(long fd, u8 *buf, u64 n)
{
	u64 done = 0;
	while (done < n) {
		u64 want = n - done;
		if (want > (1u << 20))
			want = 1u << 20;
		long r = sys_read(fd, buf + done, want);
		if (r <= 0)
			return done ? (long)done : (r < 0 ? r : -1);
		done += (u64)r;
	}
	return (long)done;
}

/* un petit fichier entier (malloc) -> son contenu, 0 sinon */
static u8 *fw_file(const char *path, u32 *plen, u32 max)
{
	long fd = sys_open(path, O_READ);
	if (fd < 0) {
		slog("   %s illisible (%ld) : il vient de linux-firmware (nvidia/tu116/gsp)\n", path, fd);
		return 0;
	}
	long size = sys_seek(fd, 0, 2);
	sys_seek(fd, 0, 0);
	if (size <= 0 || size > (long)max) {
		slog("   %s : taille %ld inattendue (au plus %u)\n", path, size, max);
		sys_close(fd);
		return 0;
	}
	u8 *b = malloc((u64)size);
	if (!b) {
		slog("   %s : pas de mémoire (%ld octets)\n", path, size);
		sys_close(fd);
		return 0;
	}
	long r = read_full(fd, b, (u64)size);
	sys_close(fd);
	if (r != size) {
		slog("   %s : %ld octets lus sur %ld\n", path, r, size);
		free(b);
		return 0;
	}
	*plen = (u32)size;
	return b;
}

/* r535_gsp_elf_section, sans charger tout l'ELF : l'en-tête, la table des sections et ses noms sont lus, puis
 * .fwimage va directement en mémoire DMA (l'image que la table radix3 décrit) et la signature des TU11x dans sa
 * propre mémoire DMA (taille arrondie à 256, comme nouveau) */
static int gsp_elf_load(void)
{
	long fd = sys_open(FW_GSP, O_READ);
	if (fd < 0) {
		slog("   %s illisible (%ld) : il vient de linux-firmware (nvidia/tu102/gsp, lien de tu116)\n", FW_GSP, fd);
		return -1;
	}
	int rc = -1;
	long fsize = sys_seek(fd, 0, 2);
	static u8 eh[64], sh[64 * 64];
	static char names[4097];
	if (fsize < 64 || sys_seek(fd, 0, 0) != 0 || read_full(fd, eh, 64) != 64) {
		slog("   %s : en-tête ELF illisible (taille %ld)\n", FW_GSP, fsize);
		goto out;
	}
	if (eh[0] != 0x7f || eh[1] != 'E' || eh[2] != 'L' || eh[3] != 'F' || eh[4] != 2 || eh[5] != 1) {
		slog("   %s : pas un ELF 64 bits petit-boutiste (%02x %02x %02x %02x %u %u)\n", FW_GSP, eh[0], eh[1], eh[2],
		     eh[3], eh[4], eh[5]);
		goto out;
	}
	u64 shoff = get64(eh + 0x28);
	u32 shentsize = get16(eh + 0x3a), shnum = get16(eh + 0x3c), shstrndx = get16(eh + 0x3e);
	if (shentsize != 64 || !shnum || shnum > 64 || shstrndx >= shnum || shoff + shnum * 64ull > (u64)fsize) {
		slog("   %s : table des sections inattendue (à %lx, %u de %u octets, noms %u)\n", FW_GSP,
		     (unsigned long)shoff, shnum, shentsize, shstrndx);
		goto out;
	}
	if (sys_seek(fd, (long)shoff, 0) != (long)shoff || read_full(fd, sh, shnum * 64ull) != (long)(shnum * 64)) {
		slog("   %s : table des sections illisible\n", FW_GSP);
		goto out;
	}
	u64 stroff = get64(sh + shstrndx * 64 + 0x18), strsize = get64(sh + shstrndx * 64 + 0x20);
	if (!strsize || strsize > 4096 || stroff + strsize > (u64)fsize || sys_seek(fd, (long)stroff, 0) != (long)stroff ||
	    read_full(fd, (u8 *)names, strsize) != (long)strsize) {
		slog("   %s : noms des sections illisibles (%lx, %lu octets)\n", FW_GSP, (unsigned long)stroff,
		     (unsigned long)strsize);
		goto out;
	}
	names[strsize] = 0;
	u64 img_off = 0, img_size = 0, sig_off = 0, sig_size = 0;
	int have_img = 0, have_sig = 0;
	for (u32 i = 0; i < shnum; i++) {
		const u8 *s = sh + i * 64;
		u32 nm = get32(s);
		const char *name = nm < strsize ? names + nm : "?";
		u64 off = get64(s + 0x18), size = get64(s + 0x20);
		slog("   ELF section %u : %-20s à %08lx, %9lu octets\n", i, name, (unsigned long)off, (unsigned long)size);
		if (!strcmp(name, ".fwimage") && !have_img) {
			img_off = off, img_size = size, have_img = 1;
		} else if (!strcmp(name, GSP_SIG_SECTION) && !have_sig) {
			sig_off = off, sig_size = size, have_sig = 1;
		}
	}
	if (!have_img || !have_sig) {
		slog("   %s : section %s introuvable\n", FW_GSP, !have_img ? ".fwimage" : GSP_SIG_SECTION);
		goto out;
	}
	if (!img_size || img_size > (64u << 20) || img_off + img_size > (u64)fsize || !sig_size || sig_size > 0x10000 ||
	    sig_off + sig_size > (u64)fsize) {
		slog("   %s : tailles inattendues (image %lu, signature %lu)\n", FW_GSP, (unsigned long)img_size,
		     (unsigned long)sig_size);
		goto out;
	}
	/* nvkm_firmware_ctor (IMG_SGT : des pages de 4 Ko ; ici une seule zone contiguë, même contenu) */
	if (gmem_ctor(&g_fw, GALIGN(img_size, GSP_PAGE_SIZE), "image RM") < 0)
		goto out;
	long t0 = sys_time_ms();
	if (sys_seek(fd, (long)img_off, 0) != (long)img_off || read_full(fd, g_fw.data, img_size) != (long)img_size) {
		slog("   %s : .fwimage illisible\n", FW_GSP);
		goto out;
	}
	g_fw_len = img_size;
	slog("   .fwimage : %lu octets (%#lx) lus en %ld ms ; début %02x %02x %02x %02x\n", (unsigned long)img_size,
	     (unsigned long)img_size, sys_time_ms() - t0, g_fw.data[0], g_fw.data[1], g_fw.data[2], g_fw.data[3]);
	if (gmem_ctor(&g_sig, GALIGN(sig_size, 256), "signature") < 0)
		goto out;
	if (sys_seek(fd, (long)sig_off, 0) != (long)sig_off || read_full(fd, g_sig.data, sig_size) != (long)sig_size) {
		slog("   %s : %s illisible\n", FW_GSP, GSP_SIG_SECTION);
		goto out;
	}
	slog("   %s : %lu octets (mémoire %lu)\n", GSP_SIG_SECTION, (unsigned long)sig_size, (unsigned long)g_sig.size);
	rc = 0;
out:
	sys_close(fd);
	return rc;
}

/* r535_gsp_rm_boot_ctor : le chargeur RISC-V de GSP-RM (nvfw_bin_hdr, puis RM_RISCV_UCODE_DESC) -> sa copie en
 * mémoire DMA (booter la recopie dans WPR2) et ses décalages */
static int gsp_bootloader_load(void)
{
	u32 n = 0;
	u8 *f = fw_file(FW_BOOTLOADER, &n, 1u << 20);
	if (!f)
		return -1;
	int rc = -1;
	if (n < 24 || get32(f) != 0x10de) {
		slog("   %s : pas un binaire de NVIDIA (%08x)\n", FW_BOOTLOADER, n >= 4 ? get32(f) : 0);
		goto out;
	}
	u32 hdr_off = get32(f + 12), data_off = get32(f + 16), data_size = get32(f + 20);
	const u32 need = offsetof(RM_RISCV_UCODE_DESC, monitorCodeOffset) + 4; /* ce que nouveau en lit */
	if (hdr_off + need > n || !data_size || data_off + (u64)data_size > n) {
		slog("   %s : en-tête (%x) ou données (%x+%x) hors du fichier (%u octets)\n", FW_BOOTLOADER, hdr_off,
		     data_off, data_size, n);
		goto out;
	}
	const u8 *d = f + hdr_off;
	boot_code_offset = get32(d + offsetof(RM_RISCV_UCODE_DESC, monitorCodeOffset));
	boot_data_offset = get32(d + offsetof(RM_RISCV_UCODE_DESC, monitorDataOffset));
	boot_manifest_offset = get32(d + offsetof(RM_RISCV_UCODE_DESC, manifestOffset));
	boot_app_version = get32(d + offsetof(RM_RISCV_UCODE_DESC, appVersion));
	slog("   chargeur RISC-V : %s, descripteur version %u (%u octets avant les données), chargeur %x+%x, "
	     "paramètres %x+%x\n", FW_BOOTLOADER, get32(d), data_off - hdr_off, get32(d + 4), get32(d + 8),
	     get32(d + 12), get32(d + 16));
	slog("   chargeur RISC-V : données %u octets ; code du moniteur +%x, données +%x, manifeste +%x, appVersion %u "
	     "(%#x)\n", data_size, boot_code_offset, boot_data_offset, boot_manifest_offset, boot_app_version,
	     boot_app_version);
	if (boot_code_offset >= data_size || boot_data_offset >= data_size || boot_manifest_offset >= data_size) {
		slog("   %s : décalages hors des données\n", FW_BOOTLOADER);
		goto out;
	}
	if (gmem_ctor(&g_boot, data_size, "chargeur") < 0)
		goto out;
	memcpy(g_boot.data, f + data_off, data_size);
	rc = 0;
out:
	free(f);
	return rc;
}

/* ---- booter (tu102_gsp_booter_ctor) : un micrologiciel « haute sécurité » de NVIDIA pour le falcon SEC2,
 * nvfw_bin_hdr -> nvfw_hs_header_v2 -> nvfw_hs_load_header_v2 ; ses signatures sont recopiées dans l'image au
 * premier lancement (nvkm_falcon_fw_sign / _patch) */
struct booter {
	const char *name;
	u8 *img;	/* fw->fw.img : la partie « données » du fichier */
	u32 img_len;
	u8 *sigs;	/* fw->sigs : sig_nr signatures de sig_size octets */
	u32 sig_size, sig_nr, sig_base_img;
	u32 nmem_base_img, nmem_base, nmem_size;
	u32 imem_base_img, imem_base, imem_size;
	u32 dmem_base_img, dmem_base, dmem_size;
	u32 boot_addr;
	int patched;
};

static struct booter bt_load = {.name = "booter_load"}, bt_unload = {.name = "booter_unload"};

static int booter_ctor(struct booter *b, const char *path)
{
	u32 n = 0;
	u8 *f = fw_file(path, &n, 1u << 20);
	if (!f)
		return -1;
	int rc = -1;
	if (n < 24 || get32(f) != 0x10de) {
		slog("   %s : pas un binaire de NVIDIA (%08x)\n", path, n >= 4 ? get32(f) : 0);
		goto out;
	}
	u32 hdr_off = get32(f + 12), data_off = get32(f + 16), data_size = get32(f + 20);
	if (hdr_off + 36 > n || !data_size || data_off + (u64)data_size > n) {
		slog("   %s : en-tête (%x) ou données (%x+%x) hors du fichier (%u octets)\n", path, hdr_off, data_off,
		     data_size, n);
		goto out;
	}
	/* nvfw_hs_header_v2 */
	const u8 *hs = f + hdr_off;
	u32 sig_prod_offset = get32(hs), sig_prod_size = get32(hs + 4), patch_loc = get32(hs + 8),
	    patch_sig = get32(hs + 12), meta_off = get32(hs + 16), meta_size = get32(hs + 20), num_sig = get32(hs + 24),
	    lhdr_off = get32(hs + 28), lhdr_size = get32(hs + 32);
	if (patch_loc + 4 > n || patch_sig + 4 > n || num_sig + 4 > n) {
		slog("   %s : patch_loc %x, patch_sig %x, num_sig %x hors du fichier\n", path, patch_loc, patch_sig, num_sig);
		goto out;
	}
	u32 loc = get32(f + patch_loc), sig = get32(f + patch_sig), cnt = get32(f + num_sig);
	if (!cnt || cnt > 16 || sig_prod_size % cnt || !(sig_prod_size / cnt) || (sig_prod_size / cnt) & 3) {
		slog("   %s : %u signatures pour %u octets : inattendu\n", path, cnt, sig_prod_size);
		goto out;
	}
	u32 sig_size = sig_prod_size / cnt;
	if (sig_prod_offset + (u64)sig + (u64)cnt * sig_size > n || loc + (u64)sig_size > data_size) {
		slog("   %s : signatures (%x+%x+%u*%u) ou leur place dans l'image (%x) hors limites\n", path,
		     sig_prod_offset, sig, cnt, sig_size, loc);
		goto out;
	}
	/* nvfw_hs_load_header_v2 */
	if (lhdr_off + 20 + 16ull > n) {
		slog("   %s : en-tête de chargement (%x) hors du fichier\n", path, lhdr_off);
		goto out;
	}
	const u8 *lh = f + lhdr_off;
	u32 os_code_offset = get32(lh), os_code_size = get32(lh + 4), os_data_offset = get32(lh + 8),
	    os_data_size = get32(lh + 12), num_apps = get32(lh + 16);
	if (!num_apps || lhdr_off + 20 + 16ull * num_apps > n) {
		slog("   %s : %u applications : inattendu\n", path, num_apps);
		goto out;
	}
	u32 app_off = get32(lh + 20), app_size = get32(lh + 24);
	b->nmem_base_img = 0;
	b->nmem_base = os_code_offset;
	b->nmem_size = os_code_size;
	b->imem_base_img = b->nmem_size;
	b->imem_base = app_off;
	b->imem_size = app_size;
	b->dmem_base_img = os_data_offset;
	b->dmem_base = 0;
	b->dmem_size = os_data_size;
	b->boot_addr = os_code_offset;
	slog("   %s : %s, image %u octets à +%x ; %u signature(s) de %u octets à +%x, place +%x ; meta %x (%u octets)"
	     "%s ; en-tête de chargement %u octets\n", b->name, path, data_size, data_off, cnt, sig_size,
	     sig_prod_offset + sig, loc, meta_off, meta_size, "", lhdr_size);
	if (meta_size >= 12 && meta_off + 12 <= n)
		slog("   %s : fuse_ver %u, engine_id %u, ucode_id %u\n", b->name, get32(f + meta_off),
		     get32(f + meta_off + 4), get32(f + meta_off + 8));
	slog("   %s : IMEM non sûre %x+%x (image +%x), IMEM sûre %x+%x (image +%x), DMEM %x+%x (image +%x), départ %x, "
	     "%u application(s)\n", b->name, b->nmem_base, b->nmem_size, b->nmem_base_img, b->imem_base, b->imem_size,
	     b->imem_base_img, b->dmem_base, b->dmem_size, b->dmem_base_img, b->boot_addr, num_apps);
	if (!b->nmem_size || b->nmem_size & 0xff || !b->imem_size || b->imem_size & 0xff || !b->dmem_size ||
	    b->dmem_size & 3 || b->nmem_base & 0xff || b->imem_base & 0xff ||
	    b->nmem_base_img + (u64)b->nmem_size > data_size || b->imem_base_img + (u64)b->imem_size > data_size ||
	    b->dmem_base_img + (u64)b->dmem_size > data_size) {
		slog("   %s : morceaux hors de l'image ou pas en blocs de 256 octets : arrêt\n", b->name);
		goto out;
	}
	b->img = malloc(data_size);
	b->sigs = malloc((u64)cnt * sig_size);
	if (!b->img || !b->sigs) {
		slog("   %s : pas de mémoire\n", b->name);
		goto out;
	}
	memcpy(b->img, f + data_off, data_size);
	memcpy(b->sigs, f + sig_prod_offset + sig, (u64)cnt * sig_size);
	b->img_len = data_size;
	b->sig_size = sig_size;
	b->sig_nr = cnt;
	b->sig_base_img = loc;
	rc = 0;
out:
	free(f);
	return rc;
}

/* nvkm_falcon_fw_boot(booter, ..., mbox0_ok 0) avec gm200_flcn_fw : signature (gm200_flcn_fw_signature), remise à
 * zéro, chargement par PIO sans chargeur (gm200_flcn_fw_load), lancement (gm200_flcn_fw_boot) -> 0 si la boîte 0
 * revient à 0 */
static int booter_boot(struct booter *b, u32 mbox0, u32 mbox1)
{
	const u32 S = FALCON_SEC2;
	slog("   %s sur SEC2 : avant, CPUCTL %08x HWCFG %08x boîtes %08x %08x\n", b->name, xrd(S, FLCN_CPUCTL),
	     xrd(S, FLCN_HWCFG), xrd(S, FLCN_MAILBOX0), xrd(S, FLCN_MAILBOX1));
	if (!b->patched) {
		/* gm200_flcn_fw_signature : nvkm_falcon_enable, puis le registre de débogage : bit 20 -> la signature 1 */
		if (xenable(S) < 0)
			return -1;
		u32 dbg = xrd(S, FLCN_DEBUG_SEC2);
		u32 idx = dbg & 0x00100000 ? 1 : 0;
		slog("   %s : SEC2 débogage (0x840408) %08x -> signature %u sur %u (%s)\n", b->name, dbg, idx, b->sig_nr,
		     idx ? "falcon de DÉBOGAGE" : "production");
		if (idx >= b->sig_nr) {
			slog("   %s : pas de signature %u dans le fichier : arrêt\n", b->name, idx);
			return -1;
		}
		/* nvkm_falcon_fw_patch */
		memcpy(b->img + b->sig_base_img, b->sigs + idx * b->sig_size, b->sig_size);
		slog("   %s : signature recopiée à +%x : %08x %08x %08x %08x\n", b->name, b->sig_base_img,
		     get32(b->img + b->sig_base_img), b->sig_size > 4 ? get32(b->img + b->sig_base_img + 4) : 0,
		     b->sig_size > 8 ? get32(b->img + b->sig_base_img + 8) : 0,
		     b->sig_size > 12 ? get32(b->img + b->sig_base_img + 12) : 0);
		b->patched = 1;
	}
	/* gm200_flcn_fw_reset : nvkm_falcon_reset */
	if (xreset(S) < 0)
		return -1;
	u32 hw = xrd(S, FLCN_HWCFG), code_limit = (hw & 0x1ff) << 8, data_limit = (hw & 0x3fe00) >> 1;
	if (b->nmem_base + b->nmem_size > code_limit || b->imem_base + b->imem_size > code_limit ||
	    b->dmem_base + b->dmem_size > data_limit) {
		slog("   %s : SEC2 IMEM %x, DMEM %x (HWCFG %08x) : trop petites, arrêt\n", b->name, code_limit, data_limit,
		     hw);
		return -1;
	}
	/* gm200_flcn_fw_load, sans instance (fw->inst) ni chargeur (fw->boot) */
	xmask(S, FLCN_FBIF_CTL, 0x80, 0x80);
	xwr(S, FLCN_DMACTL, 0);
	ximem_wr(S, b->img + b->nmem_base_img, b->nmem_base, b->nmem_size, b->nmem_base >> 8, 0);
	ximem_wr(S, b->img + b->imem_base_img, b->imem_base, b->imem_size, b->imem_base >> 8, 1);
	xdmem_wr(S, b->img + b->dmem_base_img, b->dmem_base, b->dmem_size);
	/* gm200_flcn_fw_boot */
	slog("   %s : chargé (IMEM %x+%x et %x+%x sûre, DMEM %x+%x) ; lancement, boîtes %08x %08x\n", b->name,
	     b->nmem_base, b->nmem_size, b->imem_base, b->imem_size, b->dmem_base, b->dmem_size, mbox0, mbox1);
	xwr(S, FLCN_MAILBOX0, mbox0);
	xwr(S, FLCN_MAILBOX1, mbox1);
	xwr(S, FLCN_BOOTVEC, b->boot_addr);
	long t0 = sys_time_ms();
	xwr(S, FLCN_CPUCTL, 0x2);
	int t = xwait(S, FLCN_CPUCTL, 0x10, 0x10, 2000);
	u32 m0 = xrd(S, FLCN_MAILBOX0), m1 = xrd(S, FLCN_MAILBOX1);
	slog("   %s : SEC2 %s en %ld ms ; CPUCTL %08x, boîtes %08x %08x (attendu : boîte 0 = 0)\n", b->name,
	     t < 0 ? "PAS ARRÊTÉ" : "arrêté", sys_time_ms() - t0, xrd(S, FLCN_CPUCTL), m0, m1);
	return t < 0 || m0 != 0 ? -1 : 0;
}

/* ---- nvkm_gsp_radix3_sg : la table à trois niveaux qui décrit l'image de GSP-RM page par page (niveau 0 : une
 * entrée vers le niveau 1 ; niveau 1 : une entrée par page du niveau 2 ; niveau 2 : une entrée par page de
 * l'image). Les tailles comme nouveau (le niveau 2 : (taille / 4 Ko) * 8 octets, arrondi à 4 Ko). */
static int radix3_build(void)
{
	u64 len = g_fw_len;
	u32 pages = (u32)GDIV_UP(len, GSP_PAGE_SIZE);
	u64 bufsize = GALIGN((len / GSP_PAGE_SIZE) * sizeof(u64), GSP_PAGE_SIZE);
	u32 lvl2_pages = (u32)(bufsize / GSP_PAGE_SIZE);
	if (!lvl2_pages || lvl2_pages > 512 || (u64)lvl2_pages * 512 < pages) {
		slog("   radix3 : %u pages d'image pour %u pages de niveau 2 : impossible\n", pages, lvl2_pages);
		return -1;
	}
	if (gmem_ctor(&g_lvl0, GSP_PAGE_SIZE, "radix3 0") < 0 || gmem_ctor(&g_lvl1, GSP_PAGE_SIZE, "radix3 1") < 0 ||
	    gmem_ctor(&g_lvl2, bufsize, "radix3 2") < 0)
		return -1;
	u64 *pte = (u64 *)g_lvl0.data;
	pte[0] = g_lvl1.addr;
	pte = (u64 *)g_lvl1.data;
	for (u32 i = 0; i < lvl2_pages; i++)
		pte[i] = g_lvl2.addr + ((u64)i << GSP_PAGE_SHIFT);
	pte = (u64 *)g_lvl2.data;
	for (u32 i = 0; i < pages; i++)
		pte[i] = g_fw.addr + ((u64)i << GSP_PAGE_SHIFT);
	slog("   radix3 : niveau 0 -> %lx ; niveau 1 : %u entrées -> %lx.. ; niveau 2 : %u entrées (sur %u), "
	     "%lx .. %lx\n", (unsigned long)g_lvl1.addr, lvl2_pages, (unsigned long)g_lvl2.addr, pages,
	     lvl2_pages * 512, (unsigned long)pte[0], (unsigned long)pte[pages - 1]);
	return 0;
}

/* ---- r535_gsp_libos_init, _rmargs_init, _shared_init, _set_rmargs */
static u64 libos_id8(const char *name)
{
	u64 id = 0;
	for (int i = 0; i < 8 && *name; i++, name++)
		id = (id << 8) | (u8)*name;
	return id;
}

/* create_pte_array : l'adresse de chaque page du tampon, écrite dans le tampon lui-même à partir du mot 1 */
static void create_pte_array(u64 *ptes, u64 addr, u64 size)
{
	u32 num_pages = (u32)GDIV_UP(size, GSP_PAGE_SIZE);
	for (u32 i = 0; i < num_pages; i++)
		ptes[i] = addr + ((u64)i << GSP_PAGE_SHIFT);
}

static int shared_init(void)
{
	const u32 cmdq_size = 0x40000, msgq_size = 0x40000;
	shm_ptes_nr = (cmdq_size + msgq_size) >> GSP_PAGE_SHIFT;
	shm_ptes_nr += (u32)GDIV_UP(shm_ptes_nr * sizeof(u64), GSP_PAGE_SIZE);
	shm_ptes_size = (u32)GALIGN(shm_ptes_nr * sizeof(u64), GSP_PAGE_SIZE);
	if (gmem_ctor(&g_shm, shm_ptes_size + cmdq_size + msgq_size, "files") < 0)
		return -1;
	u64 *ptes = (u64 *)g_shm.data;
	cmdq_ptr = g_shm.data + shm_ptes_size;
	msgq_ptr = cmdq_ptr + cmdq_size;
	for (u32 i = 0; i < shm_ptes_nr; i++)
		ptes[i] = g_shm.addr + ((u64)i << GSP_PAGE_SHIFT);
	msgqTxHeader *tx = (msgqTxHeader *)cmdq_ptr;
	tx->version = 0;
	tx->size = cmdq_size;
	tx->entryOff = GSP_PAGE_SIZE;
	tx->msgSize = GSP_PAGE_SIZE;
	tx->msgCount = (tx->size - tx->entryOff) / tx->msgSize;
	tx->writePtr = 0;
	tx->flags = 1;
	tx->rxHdrOff = sizeof(msgqTxHeader); /* offsetof(typeof(*cmdq), rx.readPtr) */
	msgqRxHeader *cmdq_rx = (msgqRxHeader *)(cmdq_ptr + sizeof(msgqTxHeader));
	msgqTxHeader *msgq_tx = (msgqTxHeader *)msgq_ptr;
	msgqRxHeader *msgq_rx = (msgqRxHeader *)(msgq_ptr + sizeof(msgqTxHeader));
	cmdq.cnt = tx->msgCount;
	cmdq.wptr = &tx->writePtr;
	cmdq.rptr = &msgq_rx->readPtr; /* (GSP-RM écrit où il en est de notre file dans l'en-tête de la sienne) */
	cmdq.seq = 0;
	msgq.cnt = tx->msgCount;
	msgq.wptr = &msgq_tx->writePtr;
	msgq.rptr = &cmdq_rx->readPtr;
	slog("   files partagées : %u entrées de table (%u octets), cmdq +%x, msgq +%x, %u éléments de 4 Ko chacune\n",
	     shm_ptes_nr, shm_ptes_size, (u32)(cmdq_ptr - g_shm.data), (u32)(msgq_ptr - g_shm.data), cmdq.cnt);
	return 0;
}

static int libos_init(void)
{
	if (gmem_ctor(&g_libos, 0x1000, "libos") < 0)
		return -1;
	LibosMemoryRegionInitArgument *args = (LibosMemoryRegionInitArgument *)g_libos.data;
	static const char *const nm[3] = {"LOGINIT", "LOGINTR", "LOGRM"};
	struct gmem *lg[3] = {&g_loginit, &g_logintr, &g_logrm};
	for (int i = 0; i < 3; i++) {
		if (gmem_ctor(lg[i], 0x10000, nm[i]) < 0)
			return -1;
		args[i].id8 = libos_id8(nm[i]);
		args[i].pa = lg[i]->addr;
		args[i].size = lg[i]->size;
		args[i].kind = LIBOS_MEMORY_REGION_CONTIGUOUS;
		args[i].loc = LIBOS_MEMORY_REGION_LOC_SYSMEM;
		create_pte_array((u64 *)(lg[i]->data + sizeof(u64)), lg[i]->addr, lg[i]->size);
	}
	/* r535_gsp_rmargs_init(resume = false) */
	if (shared_init() < 0 || gmem_ctor(&g_rmargs, 0x1000, "RMARGS") < 0)
		return -1;
	GSP_ARGUMENTS_CACHED *ra = (GSP_ARGUMENTS_CACHED *)g_rmargs.data;
	ra->messageQueueInitArguments.sharedMemPhysAddr = g_shm.addr;
	ra->messageQueueInitArguments.pageTableEntryCount = shm_ptes_nr;
	ra->messageQueueInitArguments.cmdQueueOffset = (u64)(cmdq_ptr - g_shm.data);
	ra->messageQueueInitArguments.statQueueOffset = (u64)(msgq_ptr - g_shm.data);
	ra->srInitArguments.oldLevel = 0;
	ra->srInitArguments.flags = 0;
	ra->srInitArguments.bInPMTransition = 0;
	args[3].id8 = libos_id8("RMARGS");
	args[3].pa = g_rmargs.addr;
	args[3].size = g_rmargs.size;
	args[3].kind = LIBOS_MEMORY_REGION_CONTIGUOUS;
	args[3].loc = LIBOS_MEMORY_REGION_LOC_SYSMEM;
	for (int i = 0; i < 4; i++)
		slog("   libos[%d] : id8 %016lx, pa %010lx, %6lu octets, type %u, lieu %u\n", i,
		     (unsigned long)args[i].id8, (unsigned long)args[i].pa, (unsigned long)args[i].size, args[i].kind,
		     args[i].loc);
	slog("   RMARGS : files à %010lx, %u entrées, cmdq +%lx, msgq +%lx ; sr : niveau %u, drapeaux %u, transition %u\n",
	     (unsigned long)ra->messageQueueInitArguments.sharedMemPhysAddr,
	     ra->messageQueueInitArguments.pageTableEntryCount,
	     (unsigned long)ra->messageQueueInitArguments.cmdQueueOffset,
	     (unsigned long)ra->messageQueueInitArguments.statQueueOffset, ra->srInitArguments.oldLevel,
	     ra->srInitArguments.flags, ra->srInitArguments.bInPMTransition);
	return 0;
}

/* ---- les noms, pour le journal */
static const char *const ev_names[] = {
	"FIRST_EVENT", "GSP_INIT_DONE", "GSP_RUN_CPU_SEQUENCER", "POST_EVENT", "RC_TRIGGERED", "MMU_FAULT_QUEUED",
	"OS_ERROR_LOG", "RG_LINE_INTR", "GPUACCT_PERFMON_UTIL_SAMPLES", "SIM_READ", "SIM_WRITE",
	"SEMAPHORE_SCHEDULE_CALLBACK", "UCODE_LIBOS_PRINT", "VGPU_GSP_PLUGIN_TRIGGERED",
	"PERF_GPU_BOOST_SYNC_LIMITS_CALLBACK", "PERF_BRIDGELESS_INFO_UPDATE", "VGPU_CONFIG", "DISPLAY_MODESET",
	"EXTDEV_INTR_SERVICE", "NVLINK_INBAND_RECEIVED_DATA_256", "NVLINK_INBAND_RECEIVED_DATA_512",
	"NVLINK_INBAND_RECEIVED_DATA_1024", "NVLINK_INBAND_RECEIVED_DATA_2048", "NVLINK_INBAND_RECEIVED_DATA_4096",
	"TIMED_SEMAPHORE_RELEASE", "NVLINK_IS_GPU_DEGRADED", "PFM_REQ_HNDLR_STATE_SYNC_CALLBACK",
	"GSP_SEND_USER_SHARED_DATA", "NVLINK_FAULT_UP", "GSP_LOCKDOWN_NOTICE", "MIG_CI_CONFIG_UPDATE"};
_Static_assert(sizeof ev_names / sizeof ev_names[0] == NV_VGPU_MSG_EVENT_NUM_EVENTS - NV_VGPU_MSG_EVENT_FIRST_EVENT,
	       "les événements de msgfn.h");

static const char *fn_name(u32 fn)
{
	if (fn >= NV_VGPU_MSG_EVENT_FIRST_EVENT && fn < NV_VGPU_MSG_EVENT_NUM_EVENTS)
		return ev_names[fn - NV_VGPU_MSG_EVENT_FIRST_EVENT];
	switch (fn) {
	case NV_VGPU_MSG_FUNCTION_FREE: return "FREE";
	case NV_VGPU_MSG_FUNCTION_GSP_RM_CONTROL: return "GSP_RM_CONTROL";
	case NV_VGPU_MSG_FUNCTION_GSP_RM_ALLOC: return "GSP_RM_ALLOC";
	case NV_VGPU_MSG_FUNCTION_UNLOADING_GUEST_DRIVER: return "UNLOADING_GUEST_DRIVER";
	case NV_VGPU_MSG_FUNCTION_GET_GSP_STATIC_INFO: return "GET_GSP_STATIC_INFO";
	case NV_VGPU_MSG_FUNCTION_CONTINUATION_RECORD: return "CONTINUATION_RECORD";
	case NV_VGPU_MSG_FUNCTION_GSP_SET_SYSTEM_INFO: return "GSP_SET_SYSTEM_INFO";
	case NV_VGPU_MSG_FUNCTION_SET_REGISTRY: return "SET_REGISTRY";
	default: return "?";
	}
}

/* r535_gsp_msg_dump */
static void msg_dump(const struct nvfw_gsp_rpc *rpc)
{
	u32 len = rpc->length >= sizeof *rpc ? rpc->length - (u32)sizeof *rpc : 0;
	slog("   message fn %#x (%s), longueur %#x/%#x, résultat %#x, privé %#x, séquence %u\n", rpc->function,
	     fn_name(rpc->function), rpc->length, len, rpc->rpc_result, rpc->rpc_result_private, rpc->sequence);
	hexdump("msg", rpc->data, umin(len, 64), 0);
}

/* ---- la file de commandes (rpc.c) */
enum { REPLY_NOSEQ, REPLY_RECV };

#define to_rpc(payload) ((struct nvfw_gsp_rpc *)((u8 *)(payload) - sizeof(struct nvfw_gsp_rpc)))
#define to_msg(rpc) ((struct r535_gsp_msg *)((u8 *)(rpc) - sizeof(struct r535_gsp_msg)))

/* r535_gsp_rpc_get + r535_gsp_cmdq_get : un élément à zéro (pages entières), l'en-tête du RPC rempli -> la place
 * des paramètres. Au-delà d'un élément (16 pages), nouveau découpe en CONTINUATION_RECORD : pas fait ici (aucun
 * de nos RPC n'en a besoin), refusé. */
static void *rpc_get(u32 fn, u32 payload_size)
{
	const u32 max_payload = GSP_MSG_MAX_SIZE - GSP_MSG_HDR_SIZE - (u32)sizeof(struct nvfw_gsp_rpc);
	if (payload_size > max_payload) {
		slog("   RPC %s : %u octets, plus qu'un élément (%u) : pas fait ici\n", fn_name(fn), payload_size,
		     max_payload);
		return 0;
	}
	u32 gsp_rpc_len = (u32)GALIGN(sizeof(struct nvfw_gsp_rpc) + payload_size, sizeof(u64));
	u32 size = (u32)GALIGN(GSP_MSG_HDR_SIZE + gsp_rpc_len, GSP_MSG_MIN_SIZE);
	struct r535_gsp_msg *msg = calloc(1, size);
	if (!msg) {
		slog("   RPC %s : pas de mémoire\n", fn_name(fn));
		return 0;
	}
	msg->checksum = gsp_rpc_len; /* (comme nouveau : la longueur, gardée là jusqu'à l'envoi) */
	struct nvfw_gsp_rpc *rpc = (struct nvfw_gsp_rpc *)msg->data;
	rpc->header_version = 0x03000000;
	rpc->signature = ('C' << 24) | ('P' << 16) | ('R' << 8) | 'V';
	rpc->function = fn;
	rpc->rpc_result = 0xffffffff;
	rpc->rpc_result_private = 0xffffffff;
	rpc->length = (u32)sizeof(*rpc) + payload_size;
	return rpc->data;
}

/* r535_gsp_cmdq_push : la somme de contrôle (le XOR des mots de 64 bits de l'élément, replié sur 32 bits), le
 * numéro de séquence, le nombre de pages ; la copie dans la file (qui peut tourner), puis le pointeur d'écriture et
 * l'avis au GSP (0 dans 0x110c00) */
static int cmdq_push(struct nvfw_gsp_rpc *rpc)
{
	struct r535_gsp_msg *msg = to_msg(rpc);
	u32 gsp_rpc_len = msg->checksum;
	u32 len = (u32)GALIGN(GSP_MSG_HDR_SIZE + gsp_rpc_len, GSP_PAGE_SIZE);
	u64 *ptr = (u64 *)msg, *end = (u64 *)((u8 *)msg + len);
	u64 csum = 0;
	msg->pad = 0;
	msg->checksum = 0;
	msg->sequence = cmdq.seq++;
	msg->elem_count = GDIV_UP(len, 0x1000);
	while (ptr < end)
		csum ^= *ptr++;
	msg->checksum = (u32)(csum >> 32) ^ (u32)csum;
	u32 wptr = *cmdq.wptr, off = 0;
	if (!rpc_quiet)
		slog("   cmdq <- %s (fn %u) : RPC %u octets (en-tête compris), séquence RPC %u, élément %u, %u page(s), "
		     "somme %08x, écriture %u, lecture (GSP) %u\n", fn_name(rpc->function), rpc->function, rpc->length,
		     rpc->sequence, msg->sequence, msg->elem_count, msg->checksum, wptr, *cmdq.rptr);
	if (wptr >= cmdq.cnt) {
		slog("   cmdq : pointeur d'écriture %u hors de la file\n", wptr);
		free(msg);
		return -1;
	}
	do {
		u32 avail = 0;
		long t0 = sys_time_ms();
		for (;;) {
			u32 r = *cmdq.rptr;
			if (r >= cmdq.cnt) {
				slog("   cmdq : pointeur de lecture du GSP %u hors de la file\n", r);
				free(msg);
				return -1;
			}
			avail = r + cmdq.cnt - wptr - 1;
			if (avail >= cmdq.cnt)
				avail -= cmdq.cnt;
			if (avail >= 1)
				break;
			if (sys_time_ms() - t0 > 1000) {
				slog("   cmdq : pleine depuis 1 s (écriture %u, lecture %u)\n", wptr, r);
				free(msg);
				return -1;
			}
			sys_sleep(1);
		}
		u8 *cqe = cmdq_ptr + 0x1000 + wptr * 0x1000;
		u32 stp = umin(avail, cmdq.cnt - wptr);
		u32 size = umin(len, stp * GSP_PAGE_SIZE);
		memcpy(cqe, (u8 *)msg + off, size);
		wptr += GDIV_UP(size, 0x1000);
		if (wptr == cmdq.cnt)
			wptr = 0;
		off += size;
		len -= size;
	} while (len);
	__sync_synchronize();
	*cmdq.wptr = wptr;
	__sync_synchronize();
	fwr(GSP_QUEUE_HEAD0, 0);
	free(msg);
	return 0;
}

/* ---- la file de messages (rpc.c) ; les attentes par pas de 1 ms, avec un état toutes les secondes */
static long wait_t0, wait_last;

static int msgq_wait(u32 gsp_rpc_len, long deadline)
{
	u32 rptr = *msgq.rptr;
	u32 size = (u32)GDIV_UP(GSP_MSG_HDR_SIZE + gsp_rpc_len, GSP_PAGE_SIZE);
	if (!size || size >= msgq.cnt) {
		slog("   msgq : message de %u octets, plus grand que la file\n", gsp_rpc_len);
		return -1;
	}
	for (;;) {
		u32 wptr = *msgq.wptr;
		if (wptr >= msgq.cnt || rptr >= msgq.cnt) {
			slog("   msgq : pointeurs hors de la file (écriture %u, lecture %u)\n", wptr, rptr);
			return -1;
		}
		u32 used = wptr + msgq.cnt - rptr;
		if (used >= msgq.cnt)
			used -= msgq.cnt;
		if (used >= size)
			return (int)used;
		long now = sys_time_ms();
		if (now >= deadline) {
			slog("   msgq : rien après %ld ms\n", now - wait_t0);
			show_queues("files");
			show_falcons("falcons");
			return -1;
		}
		if (now - wait_last >= 1000) {
			wait_last = now;
			char w[40];
			snprintf(w, sizeof w, "attente, %ld ms", now - wait_t0);
			show_queues(w);
			show_falcons("         falcons");
		}
		sys_sleep(1);
	}
}

static struct r535_gsp_msg *msgq_entry(void)
{
	return (struct r535_gsp_msg *)(msgq_ptr + GSP_PAGE_SIZE + *msgq.rptr * GSP_PAGE_SIZE);
}

struct msg_info {
	long deadline;
	u32 gsp_rpc_len;
	u8 *buf;
	int continuation;
};

/* r535_gsp_msgq_recv_one_elem : un élément, peut-être à cheval sur la fin de la file. Pour la suite d'un grand
 * message (CONTINUATION_RECORD), son en-tête de RPC est sauté ; quand elle tourne, la fin est recopiée juste après
 * (nouveau laisse là un trou de 32 octets : corrigé ici) */
static u8 *recv_one_elem(struct msg_info *info)
{
	u8 *buf = info->buf;
	u32 rptr = *msgq.rptr;
	u32 expected = info->gsp_rpc_len;
	if (msgq_wait(expected, info->deadline) < 0)
		return 0;
	struct r535_gsp_msg *mqe = msgq_entry();
	const u32 hdr = (u32)sizeof(struct nvfw_gsp_rpc);
	if (info->continuation) {
		struct nvfw_gsp_rpc *rpc = (struct nvfw_gsp_rpc *)mqe->data;
		if (rpc->function != NV_VGPU_MSG_FUNCTION_CONTINUATION_RECORD) {
			slog("   msgq : la suite d'un grand message n'est pas un CONTINUATION_RECORD\n");
			msg_dump(rpc);
			return 0;
		}
	}
	u32 size = (u32)GALIGN(expected + GSP_MSG_HDR_SIZE, GSP_PAGE_SIZE);
	u32 len = (msgq.cnt - rptr) * GSP_PAGE_SIZE - GSP_MSG_HDR_SIZE;
	len = umin(expected, len);
	u32 skip = info->continuation ? hdr : 0;
	if (len < skip) {
		slog("   msgq : en-tête de la suite coupé par la fin de la file : pas fait\n");
		return 0;
	}
	memcpy(buf, mqe->data + skip, len - skip);
	expected -= len;
	if (expected) {
		slog("   msgq : élément à cheval sur la fin de la file (%u octets puis %u au début)\n", len, expected);
		memcpy(buf + len - skip, msgq_ptr + GSP_PAGE_SIZE, expected);
	}
	if (mqe->elem_count != size / GSP_PAGE_SIZE)
		slog("   msgq : l'élément dit %u page(s), sa longueur %u\n", mqe->elem_count, size / GSP_PAGE_SIZE);
	rptr = (rptr + size / GSP_PAGE_SIZE) % msgq.cnt;
	__sync_synchronize();
	*msgq.rptr = rptr;
	return buf;
}

/* r535_gsp_msgq_recv -> le RPC reçu (en-tête compris, malloc), 0 sinon */
static struct nvfw_gsp_rpc *msgq_recv(u32 gsp_rpc_len, long deadline)
{
	const u32 max_rpc_size = GSP_MSG_MAX_SIZE - GSP_MSG_HDR_SIZE;
	const u32 hdr = (u32)sizeof(struct nvfw_gsp_rpc);
	struct nvfw_gsp_rpc *rpc = (struct nvfw_gsp_rpc *)msgq_entry()->data;
	u32 expected = gsp_rpc_len;
	if (rpc->length > max_rpc_size || rpc->length < hdr) {
		slog("   msgq : longueur %u (entre %u et %u attendue)\n", rpc->length, hdr, max_rpc_size);
		msg_dump(rpc);
		return 0;
	}
	u32 first = rpc->length;
	u32 alloc = first > expected ? first : expected;
	if (alloc > (4u << 20)) {
		slog("   msgq : message de %u octets attendu : trop grand\n", alloc);
		return 0;
	}
	u8 *buf = malloc(alloc);
	if (!buf) {
		slog("   msgq : pas de mémoire (%u octets)\n", alloc);
		return 0;
	}
	struct msg_info info = {deadline, first, buf, 0};
	if (!recv_one_elem(&info)) {
		free(buf);
		return 0;
	}
	if (expected <= max_rpc_size || first >= expected)
		return (struct nvfw_gsp_rpc *)buf;
	/* un grand message : la suite en CONTINUATION_RECORD, leurs données mises bout à bout */
	info.buf += first;
	expected -= first;
	while (expected) {
		if (msgq_wait(hdr, deadline) < 0) {
			free(buf);
			return 0;
		}
		rpc = (struct nvfw_gsp_rpc *)msgq_entry()->data;
		if (rpc->length < hdr || rpc->length > max_rpc_size || rpc->length - hdr > expected) {
			slog("   msgq : suite de %u octets pour %u attendus\n", rpc->length, expected);
			free(buf);
			return 0;
		}
		info.gsp_rpc_len = rpc->length;
		info.continuation = 1;
		u32 size = info.gsp_rpc_len - hdr;
		if (!recv_one_elem(&info)) {
			free(buf);
			return 0;
		}
		expected -= size;
		info.buf += size;
	}
	rpc = (struct nvfw_gsp_rpc *)buf;
	rpc->length = gsp_rpc_len;
	return rpc;
}

static void msg_ntfy(struct nvfw_gsp_rpc *rpc);

/* r535_gsp_msg_recv : les messages jusqu'à celui de fonction fn (les autres passent par leur traitement) ; avec
 * gsp_rpc_len, il est rendu dans *reply (à libérer) -> 0, -1 (erreur ou rien avant timeout_ms) */
static int msg_recv(u32 fn, u32 gsp_rpc_len, struct nvfw_gsp_rpc **reply, int timeout_ms)
{
	long deadline = sys_time_ms() + timeout_ms;
	wait_t0 = wait_last = sys_time_ms();
	for (;;) {
		if (msgq_wait(sizeof(struct nvfw_gsp_rpc), deadline) < 0) /* r535_gsp_msgq_peek */
			return -1;
		u32 r0 = *msgq.rptr;
		struct nvfw_gsp_rpc *rpc = msgq_recv(gsp_rpc_len, deadline);
		if (!rpc)
			return -1;
		if (!rpc_quiet)
			slog("   msgq -> %s (%#x) : %u octets, résultat %#x, séquence %u ; lecture %u -> %u (%ld ms)\n",
			     fn_name(rpc->function), rpc->function, rpc->length, rpc->rpc_result, rpc->sequence, r0, *msgq.rptr,
			     sys_time_ms() - wait_t0);
		if (rpc->rpc_result) {
			slog("   msgq : le GSP rend une erreur\n");
			msg_dump(rpc);
			free(rpc);
			return -1;
		}
		if (fn && rpc->function == fn) {
			if (gsp_rpc_len) {
				if (rpc->length < gsp_rpc_len) {
					slog("   msgq : réponse de %u octets < %u\n", rpc->length, gsp_rpc_len);
					msg_dump(rpc);
					free(rpc);
					return -1;
				}
				*reply = rpc;
				return 0;
			}
			free(rpc);
			return 0;
		}
		msg_ntfy(rpc);
		free(rpc);
		if (fn)
			continue;
		if (*msgq.rptr != *msgq.wptr)
			continue;
		return 0;
	}
}

/* r535_gsp_rpc_push / _send : la séquence (0 sans réponse attendue), l'envoi, la réponse selon la politique */
static int rpc_push(void *payload, int policy, u32 gsp_rpc_len, struct nvfw_gsp_rpc **reply, int timeout_ms)
{
	struct nvfw_gsp_rpc *rpc = to_rpc(payload);
	u32 fn = rpc->function;
	rpc->sequence = policy == REPLY_NOSEQ ? 0 : rpc_seq++;
	if (cmdq_push(rpc) < 0)
		return -1;
	if (policy == REPLY_NOSEQ)
		return 0;
	return msg_recv(fn, gsp_rpc_len, reply, timeout_ms);
}

/* ---- r535_gsp_set_system_info (sans ACPI : bValid = 0, comme nouveau sans poignée ACPI) */
static int set_system_info(void)
{
	GspSystemInfo *info = rpc_get(NV_VGPU_MSG_FUNCTION_GSP_SET_SYSTEM_INFO, sizeof(*info));
	if (!info)
		return -1;
	/* nvkm_device_pci_resource_idx : BAR0 ; BAR1 juste après (2 registres si BAR0 est de 64 bits) ; la BAR
	 * « instance » encore après */
	int i1 = P.bar_flags[0] & PCI_BAR_64 ? 2 : 1;
	int i2 = i1 + (P.bar_flags[i1] & PCI_BAR_64 ? 2 : 1);
	info->gpuPhysAddr = P.bar[0];
	info->gpuPhysFbAddr = P.bar[i1];
	info->gpuPhysInstAddr = i2 < 6 ? P.bar[i2] : 0;
	info->nvDomainBusDeviceFunc = P.addr & 0xffff; /* pci_dev_id : bus << 8 | dev << 3 | fn (sans le segment) */
	info->maxUserVa = 0x00007ffffffff000ull;       /* TASK_SIZE de Linux x86-64 (4 niveaux) */
	info->pciConfigMirrorBase = NV_PBUS_PCI_MIRROR; /* gp100_pci_func.cfg */
	info->pciConfigMirrorSize = 0x1000;
	info->acpiMethodData.bValid = 0;
	slog("   GspSystemInfo (%u octets) : BAR0 %lx, BAR1 (n°%d) %lx, instance (BAR n°%d) %lx, bus/fonction %04lx, "
	     "maxUserVa %lx, reflet PCI %x (%x), ACPI %u\n", (u32)sizeof(*info), (unsigned long)info->gpuPhysAddr, i1,
	     (unsigned long)info->gpuPhysFbAddr, i2, (unsigned long)info->gpuPhysInstAddr,
	     (unsigned long)info->nvDomainBusDeviceFunc, (unsigned long)info->maxUserVa, info->pciConfigMirrorBase,
	     info->pciConfigMirrorSize, info->acpiMethodData.bValid);
	if (!info->gpuPhysAddr || !info->gpuPhysFbAddr || !info->gpuPhysInstAddr) {
		slog("   une BAR manque : arrêt\n");
		free(to_msg(to_rpc(info)));
		return -1;
	}
	return rpc_push(info, REPLY_NOSEQ, 0, 0, 0);
}

/* ---- r535_gsp_rpc_set_registry : les entrées de r535_registry_entries (des DWORD) dans un PACKED_REGISTRY_TABLE :
 * les entrées, puis leurs noms à la suite */
static int set_registry(void)
{
	static const struct {
		const char *name;
		u32 value;
	} entries[] = {
		{"RMSecBusResetEnable", 1},
		{"RMForcePcieConfigSave", 1},
		{"RMDevidCheckIgnore", 1},
	};
	const u32 n = sizeof entries / sizeof entries[0];
	u32 size = sizeof(PACKED_REGISTRY_TABLE);
	for (u32 i = 0; i < n; i++)
		size += sizeof(PACKED_REGISTRY_ENTRY) + (u32)strlen(entries[i].name) + 1;
	PACKED_REGISTRY_TABLE *reg = rpc_get(NV_VGPU_MSG_FUNCTION_SET_REGISTRY, size);
	if (!reg)
		return -1;
	reg->numEntries = n;
	u32 str_offset = sizeof(PACKED_REGISTRY_TABLE) + n * sizeof(PACKED_REGISTRY_ENTRY);
	for (u32 i = 0; i < n; i++) {
		u32 klen = (u32)strlen(entries[i].name) + 1;
		reg->entries[i].type = 1; /* REGISTRY_TABLE_ENTRY_TYPE_DWORD */
		reg->entries[i].length = sizeof(u32);
		reg->entries[i].nameOffset = str_offset;
		memcpy((u8 *)reg + str_offset, entries[i].name, klen);
		str_offset += klen;
		reg->entries[i].data = entries[i].value;
		slog("   registre : %s = %u (nom à +%u)\n", entries[i].name, entries[i].value, reg->entries[i].nameOffset);
	}
	if (str_offset != size) {
		slog("   registre : taille %u calculée, %u écrite\n", size, str_offset);
		free(to_msg(to_rpc(reg)));
		return -1;
	}
	reg->size = size;
	return rpc_push(reg, REPLY_NOSEQ, 0, 0, 0);
}

/* ---- la disposition du haut de la VRAM (tu102_gsp_oneinit) et GspFwWprMeta (tu102_gsp_wpr_meta_init) */
static struct {
	u64 size, bios_addr, ws_addr, ws_size;
	u64 frts_addr, frts_size, boot_addr, boot_size, elf_addr, elf_size, wheap_addr, wheap_size;
	u64 wpr2_addr, wpr2_size, heap_addr, heap_size;
} L;

/* tu102_gsp_wpr_heap_size avec r535_wpr_libos2 (r535_rm_tu102) */
static u64 wpr_heap_size(void)
{
	u32 fb_size_gb = (u32)GDIV_UP(L.size, 1ull << 30);
	u64 heap = GSP_FW_HEAP_PARAM_OS_SIZE_LIBOS2 + GSP_FW_HEAP_PARAM_BASE_RM_SIZE_TU10X +
		   GALIGN((u64)GSP_FW_HEAP_PARAM_SIZE_PER_GB_FB * fb_size_gb, 1u << 20) +
		   GALIGN((u64)GSP_FW_HEAP_PARAM_CLIENT_ALLOC_SIZE, 1u << 20);
	/* (sic : nouveau compare à heap_size_min = 64, le nombre de Mo de RM, comme des octets ; sans effet ici) */
	return heap > GSP_FW_HEAP_SIZE_OVERRIDE_LIBOS2_MIN_MB ? heap : GSP_FW_HEAP_SIZE_OVERRIDE_LIBOS2_MIN_MB;
}

static int fb_layout(void)
{
	L.size = fb_size;
	L.ws_addr = ws_addr; /* tu102_gsp_vga_workspace_addr (layout() de frts.h) */
	L.ws_size = L.size - L.ws_addr;
	L.bios_addr = L.ws_addr; /* (le verrou MMU de la GA100 ne concerne pas le TU117) */
	L.frts_size = 0x100000;
	L.frts_addr = GALIGN_DOWN(L.bios_addr, 0x20000) - L.frts_size;
	L.boot_size = g_boot.size;
	L.boot_addr = GALIGN_DOWN(L.frts_addr - L.boot_size, 0x1000);
	L.elf_size = g_fw_len;
	L.elf_addr = GALIGN_DOWN(L.boot_addr - L.elf_size, 0x10000);
	L.wheap_size = wpr_heap_size();
	L.wheap_addr = GALIGN_DOWN(L.elf_addr - L.wheap_size, 0x100000);
	L.wheap_size = GALIGN_DOWN(L.elf_addr - L.wheap_addr, 0x100000);
	L.wpr2_addr = GALIGN_DOWN(L.wheap_addr - sizeof(GspFwWprMeta), 0x100000);
	L.wpr2_size = L.frts_addr + L.frts_size - L.wpr2_addr;
	L.heap_size = 0x100000;
	L.heap_addr = L.wpr2_addr - L.heap_size;
	slog("   VRAM %lu Mo ; VBIOS (espace de travail) %09lx + %lx\n", (unsigned long)(L.size >> 20),
	     (unsigned long)L.ws_addr, (unsigned long)L.ws_size);
	slog("   WPR2 %09lx .. %09lx (%lu Ko) : tas %09lx + %lx (%lu Mo), image RM %09lx + %lx, chargeur %09lx + %lx, "
	     "FRTS %09lx + %lx\n", (unsigned long)L.wpr2_addr, (unsigned long)(L.wpr2_addr + L.wpr2_size),
	     (unsigned long)(L.wpr2_size >> 10), (unsigned long)L.wheap_addr, (unsigned long)L.wheap_size,
	     (unsigned long)(L.wheap_size >> 20), (unsigned long)L.elf_addr, (unsigned long)L.elf_size,
	     (unsigned long)L.boot_addr, (unsigned long)L.boot_size, (unsigned long)L.frts_addr,
	     (unsigned long)L.frts_size);
	slog("   tas hors WPR (non-WPR heap) %09lx + %lx ; fin de WPR (gspFwWprEnd) %09lx\n", (unsigned long)L.heap_addr,
	     (unsigned long)L.heap_size, (unsigned long)GALIGN_DOWN(L.bios_addr, 0x20000));
	if (L.frts_addr != frts_addr) {
		slog("   FRTS %lx ici, %lx pour FWSEC : incohérent, arrêt\n", (unsigned long)L.frts_addr,
		     (unsigned long)frts_addr);
		return -1;
	}
	if (!(L.heap_addr >= (256ull << 20) && L.heap_addr < L.wpr2_addr && L.wpr2_addr < L.wheap_addr &&
	      L.wheap_addr < L.elf_addr && L.elf_addr + L.elf_size <= L.boot_addr &&
	      L.boot_addr + L.boot_size <= L.frts_addr && L.frts_addr + L.frts_size <= L.bios_addr &&
	      L.bios_addr < L.size)) {
		slog("   disposition incohérente : arrêt\n");
		return -1;
	}
	return 0;
}

static int wpr_meta_init(void)
{
	if (gmem_ctor(&g_meta, sizeof(GspFwWprMeta), "WprMeta") < 0)
		return -1;
	GspFwWprMeta *meta = (GspFwWprMeta *)g_meta.data;
	meta->magic = GSP_FW_WPR_META_MAGIC;
	meta->revision = GSP_FW_WPR_META_REVISION;
	meta->sysmemAddrOfRadix3Elf = g_lvl0.addr;
	meta->sizeOfRadix3Elf = L.elf_size;
	meta->sysmemAddrOfBootloader = g_boot.addr;
	meta->sizeOfBootloader = g_boot.size;
	meta->bootloaderCodeOffset = boot_code_offset;
	meta->bootloaderDataOffset = boot_data_offset;
	meta->bootloaderManifestOffset = boot_manifest_offset;
	meta->sysmemAddrOfSignature = g_sig.addr;
	meta->sizeOfSignature = g_sig.size;
	meta->gspFwRsvdStart = L.heap_addr;
	meta->nonWprHeapOffset = L.heap_addr;
	meta->nonWprHeapSize = L.heap_size;
	meta->gspFwWprStart = L.wpr2_addr;
	meta->gspFwHeapOffset = L.wheap_addr;
	meta->gspFwHeapSize = L.wheap_size;
	meta->gspFwOffset = L.elf_addr;
	meta->bootBinOffset = L.boot_addr;
	meta->frtsOffset = L.frts_addr;
	meta->frtsSize = L.frts_size;
	meta->gspFwWprEnd = GALIGN_DOWN(L.bios_addr, 0x20000);
	meta->fbSize = L.size;
	meta->vgaWorkspaceOffset = L.ws_addr;
	meta->vgaWorkspaceSize = L.ws_size;
	meta->bootCount = 0;
	meta->partitionRpcAddr = 0;
	meta->partitionRpcRequestOffset = 0;
	meta->partitionRpcReplyOffset = 0;
	meta->verified = 0;
	const u64 *q = (const u64 *)meta;
	for (int i = 0; i < 32; i += 4)
		slog("   WprMeta +%03x : %016lx %016lx %016lx %016lx\n", i * 8, (unsigned long)q[i],
		     (unsigned long)q[i + 1], (unsigned long)q[i + 2], (unsigned long)q[i + 3]);
	return 0;
}

/* ---- les messages de GSP-RM (r535_gsp_oneinit : r535_gsp_msg_ntfy_add) */

/* r535_gsp_msg_run_cpu_sequencer : des écritures de registres et des actions sur les cœurs, demandées par GSP-RM */
static int reg_ok(u32 addr)
{
	return addr < BAR0_SIZE && !(addr & 3);
}

static void seq_run(u8 *repv, u32 repc)
{
	if (repc < sizeof(rpc_run_cpu_sequencer_v17_00)) {
		slog("   séquenceur : message de %u octets, trop court\n", repc);
		return;
	}
	rpc_run_cpu_sequencer_v17_00 *seq = (rpc_run_cpu_sequencer_v17_00 *)repv;
	u32 avail = (repc - (u32)sizeof(*seq)) / 4, ptr = 0, n = 0;
	slog("   séquenceur : tampon %u mots, %u mots de commandes (%u dans le message)\n", seq->bufferSizeDWord,
	     seq->cmdIndex, avail);
	while (ptr < seq->cmdIndex) {
		if (ptr >= avail) {
			slog("   séquenceur : commande %u hors du message : arrêt du séquenceur\n", n);
			return;
		}
		const u32 *cmd = &seq->commandBuffer[ptr];
		u32 op = cmd[0], psz = (u32)GSP_SEQUENCER_PAYLOAD_SIZE_DWORDS(op);
		if (ptr + 1 + psz > avail) {
			slog("   séquenceur : commande %u (code %u) coupée : arrêt du séquenceur\n", n, op);
			return;
		}
		const u32 *pl = cmd + 1;
		ptr += 1 + psz;
		n++;
		switch (op) {
		case GSP_SEQ_BUF_OPCODE_REG_WRITE:
			if (!reg_ok(pl[0]))
				goto bad_reg;
			slog("   séq %2u : écrit %06x <- %08x\n", n, pl[0], pl[1]);
			wr(pl[0], pl[1]);
			break;
		case GSP_SEQ_BUF_OPCODE_REG_MODIFY:
			if (!reg_ok(pl[0]))
				goto bad_reg;
			slog("   séq %2u : masque %06x : %08x <- %08x (avant %08x)\n", n, pl[0], pl[1], pl[2], rd(pl[0]));
			mask(pl[0], pl[1], pl[2]);
			break;
		case GSP_SEQ_BUF_OPCODE_REG_POLL: {
			if (!reg_ok(pl[0]))
				goto bad_reg;
			u32 usec = pl[3] ? pl[3] : 4000000;
			long t0 = sys_time_ms(), dl = t0 + (usec + 999) / 1000;
			int ok = 0;
			rd(pl[0]);
			for (;;) {
				if ((rd(pl[0]) & pl[1]) == pl[2]) {
					ok = 1;
					break;
				}
				if (sys_time_ms() >= dl)
					break;
				sys_sleep(1);
			}
			slog("   séq %2u : attend %06x & %08x == %08x (%u µs, erreur %x) : %s en %ld ms (%08x)\n", n, pl[0],
			     pl[1], pl[2], usec, pl[4], ok ? "oui" : "PAS ATTEINT (continué, comme nouveau)",
			     sys_time_ms() - t0, rd(pl[0]));
			break;
		}
		case GSP_SEQ_BUF_OPCODE_DELAY_US:
			slog("   séq %2u : pause %u µs\n", n, pl[0]);
			if (pl[0])
				sys_sleep((long)((pl[0] + 999) / 1000));
			break;
		case GSP_SEQ_BUF_OPCODE_REG_STORE:
			if (!reg_ok(pl[0]))
				goto bad_reg;
			if (pl[1] >= 8) {
				slog("   séq %2u : case de sauvegarde %u (au plus 7) : arrêt du séquenceur\n", n, pl[1]);
				return;
			}
			seq->regSaveArea[pl[1]] = rd(pl[0]);
			slog("   séq %2u : garde %06x -> case %u : %08x\n", n, pl[0], pl[1], seq->regSaveArea[pl[1]]);
			break;
		case GSP_SEQ_BUF_OPCODE_CORE_RESET:
			slog("   séq %2u : remise à zéro du cœur GSP\n", n);
			flcn_reset();
			fmask(FLCN_FBIF_CTL, 0x80, 0x80);
			fwr(FLCN_DMACTL, 0);
			break;
		case GSP_SEQ_BUF_OPCODE_CORE_START:
			if (frd(FLCN_CPUCTL) & 0x40)
				fwr(FLCN_CPUCTL_ALIAS, 2);
			else
				fwr(FLCN_CPUCTL, 2);
			slog("   séq %2u : lancement du cœur GSP (CPUCTL %08x)\n", n, frd(FLCN_CPUCTL));
			break;
		case GSP_SEQ_BUF_OPCODE_CORE_WAIT_FOR_HALT: {
			int t = fwait(FLCN_CPUCTL, 0x10, 0x10, 2000);
			slog("   séq %2u : attente de l'arrêt du cœur GSP : %s (CPUCTL %08x)\n", n,
			     t < 0 ? "PAS ARRÊTÉ après 2 s" : "arrêté", frd(FLCN_CPUCTL));
			break;
		}
		case GSP_SEQ_BUF_OPCODE_CORE_RESUME: {
			slog("   séq %2u : reprise du cœur (CORE_RESUME) : remise à zéro du GSP, libos, SEC2 relancé\n", n);
			if (xreset_eng(FALCON_GSP) < 0) {
				slog("   séq %2u : remise à zéro du GSP ratée : arrêt du séquenceur\n", n);
				return;
			}
			fwr(FLCN_MAILBOX0, (u32)g_libos.addr);
			fwr(FLCN_MAILBOX1, (u32)(g_libos.addr >> 32));
			/* nvkm_falcon_start(SEC2) : nvkm_falcon_v1_start */
			if (xrd(FALCON_SEC2, FLCN_CPUCTL) & 0x40)
				xwr(FALCON_SEC2, FLCN_CPUCTL_ALIAS, 2);
			else
				xwr(FALCON_SEC2, FLCN_CPUCTL, 2);
			long t0 = sys_time_ms();
			int ok = 0;
			while (sys_time_ms() - t0 <= 2000) {
				if (rd(NV_SEC2_RESUME_DONE) & 0x04000000) {
					ok = 1;
					break;
				}
				sys_sleep(1);
			}
			u32 m0 = xrd(FALCON_SEC2, FLCN_MAILBOX0);
			slog("   séq %2u : SEC2 %s (0x1180f8 = %08x), boîte 0 %08x\n", n, ok ? "a fini" : "PAS FINI après 2 s",
			     rd(NV_SEC2_RESUME_DONE), m0);
			if (!ok || m0) {
				slog("   séq %2u : reprise ratée : arrêt du séquenceur\n", n);
				return;
			}
			fwr(FLCN_OS, boot_app_version);
			u32 rv = frd(FLCN_RISCV_ACTIVE);
			slog("   séq %2u : OS <- %#x ; RISC-V %08x (%s)\n", n, boot_app_version, rv, rv & 1 ? "actif" : "INACTIF");
			if (!(rv & 1))
				return;
			break;
		}
		default:
			slog("   séq %2u : code inconnu %08x : arrêt du séquenceur\n", n, op);
			return;
		}
		continue;
bad_reg:
		slog("   séq %2u : registre %08x hors de la BAR0 ou pas aligné : arrêt du séquenceur\n", n, pl[0]);
		return;
	}
	slog("   séquenceur : %u commande(s) faites\n", n);
}

/* les événements comptés (« copy » les cite dans son verdict) ; le dernier RC_TRIGGERED */
static u32 ev_rc, ev_mmu, ev_xid, ev_post;
static rpc_rc_triggered_v17_02 ev_rc_last;

/* les raisons d'un RC (ROBUST_CHANNEL_*, les numéros « Xid » de NVIDIA) que nous savons nommer */
static const char *rc_name(u32 x)
{
	switch (x) {
	case 13: return "exception du moteur graphique";
	case 31: return "faute de la MMU (FIFO_ERROR_MMU_ERR_FLT)";
	case 32: return "erreur du PBDMA (méthode ou GPFIFO invalide)";
	case 43: return "canal arrêté (RESETCHANNEL_VERIF_ERROR)";
	case 45: return "canal retiré (PREEMPTIVE_REMOVAL)";
	default: return "?";
	}
}

/* les registres de la dernière faute de la MMU (nouveau, fault/tu102.c : tu102_fault_info_fault ; la fenêtre des
 * fonctions virtuelles, 0xb80000) : lus seulement, GSP-RM les traite */
static void show_mmu_fault_regs(const char *when)
{
	u32 lo = rd(0xb83080), hi = rd(0xb83084), i0 = rd(0xb83088), ihi = rd(0xb8308c), i1 = rd(0xb83090),
	    st = rd(0xb83094);
	slog("   %s : faute MMU (0xb83080..94) : adresse %08x%08x, instance %08x%05x000 (moteur %02x), info %08x "
	     "(valide %u, GPC %u, hub %u, accès %x, client %02x, raison %02x), état %08x\n", when, hi, lo, ihi,
	     i0 >> 12, i0 & 0xff, i1, i1 >> 31, (i1 >> 24) & 0x1f, (i1 >> 20) & 1, (i1 >> 16) & 0xf, (i1 >> 8) & 0x7f,
	     i1 & 0x1f, st);
}

/* ce que le service (svc.h) fait d'un événement : seulement noter (pas de RPC ici, on est peut-être au milieu
 * d'une réponse attendue) */
static void (*ev_rc_hook)(const rpc_rc_triggered_v17_02 *m);
static void (*ev_mmu_hook)(void);
static void (*ev_xid_hook)(u32 xid, u32 runlist, u32 chid);

static void msg_ntfy(struct nvfw_gsp_rpc *rpc)
{
	u8 *data = rpc->data;
	u32 repc = rpc->length - (u32)sizeof(*rpc);
	switch (rpc->function) {
	case NV_VGPU_MSG_EVENT_GSP_RUN_CPU_SEQUENCER:
		seq_run(data, repc);
		break;
	case NV_VGPU_MSG_EVENT_RC_TRIGGERED: {
		/* r535_fifo_rc_triggered : un canal en erreur (« robust channel ») */
		ev_rc++;
		if (repc < sizeof(rpc_rc_triggered_v17_02)) {
			slog("   GSP-RM : RC_TRIGGERED de %u octets (%u attendus)\n", repc, (u32)sizeof(rpc_rc_triggered_v17_02));
			hexdump("rc", data, umin(repc, 64), 0);
			break;
		}
		memcpy(&ev_rc_last, data, sizeof ev_rc_last);
		const rpc_rc_triggered_v17_02 *m = &ev_rc_last;
		slog("   GSP-RM : RC_TRIGGERED : moteur %#x, canal %u, type %u (%s), portée %u, partition %u\n",
		     m->nv2080EngineType, m->chid, m->exceptType, rc_name(m->exceptType), m->scope,
		     m->partitionAttributionId);
		if (ev_rc_hook)
			ev_rc_hook(m);
		break;
	}
	case NV_VGPU_MSG_EVENT_MMU_FAULT_QUEUED:
		/* r535_gsp_msg_mmu_fault_queued : sans données (la faute est dans le tampon des fautes du client, que nous
		 * n'avons pas donné) ; les registres, pour le journal */
		ev_mmu++;
		slog("   GSP-RM : MMU_FAULT_QUEUED (%u octets) : une faute de la MMU\n", repc);
		if (repc)
			hexdump("mmu", data, umin(repc, 64), 0);
		show_mmu_fault_regs("à l'événement");
		if (ev_mmu_hook)
			ev_mmu_hook();
		break;
	case NV_VGPU_MSG_EVENT_POST_EVENT: {
		/* r535_gsp_msg_post_event : une notification pour un objet d'événement d'un client */
		ev_post++;
		if (repc < sizeof(rpc_post_event_v17_00)) {
			slog("   GSP-RM : POST_EVENT de %u octets\n", repc);
			hexdump("evt", data, umin(repc, 64), 0);
			break;
		}
		const rpc_post_event_v17_00 *e = (const rpc_post_event_v17_00 *)data;
		slog("   GSP-RM : POST_EVENT : client %08x, événement %08x, index %#x, données %#x, info16 %#x, état %#x, "
		     "%u octets\n", e->hClient, e->hEvent, e->notifyIndex, e->data, e->info16, e->status, e->eventDataSize);
		break;
	}
	case NV_VGPU_MSG_EVENT_OS_ERROR_LOG: {
		/* r535_gsp_msg_os_error_log */
		if (repc < sizeof(rpc_os_error_log_v17_00)) {
			slog("   GSP-RM : OS_ERROR_LOG de %u octets (%u attendus)\n", repc,
			     (u32)sizeof(rpc_os_error_log_v17_00));
			hexdump("err", data, umin(repc, 64), 0);
			break;
		}
		const rpc_os_error_log_v17_00 *e = (const rpc_os_error_log_v17_00 *)data;
		char s[sizeof e->errString + 1];
		u32 k = 0;
		for (; k < sizeof e->errString && e->errString[k]; k++)
			s[k] = e->errString[k] >= 32 && e->errString[k] < 127 ? e->errString[k] : ' ';
		s[k] = 0;
		ev_xid++;
		slog("   GSP-RM : ERREUR Xid:%u (liste %u, canal %u) %s\n", e->exceptType, e->runlistId, e->chid, s);
		if (ev_xid_hook)
			ev_xid_hook(e->exceptType, e->runlistId, e->chid);
		break;
	}
	case NV_VGPU_MSG_EVENT_UCODE_LIBOS_PRINT:
		/* r535_gsp_msg_libos_print (le journal de la PMU, en binaire) */
		if (repc >= 8)
			slog("   GSP-RM : journal de libos de la classe %#x (%s), %u octets\n", get32(data) >> 8,
			     get32(data) >> 8 == NV_GSP_MSG_EVENT_UCODE_LIBOS_CLASS_PMU ? "PMU" : "?", get32(data + 4));
		hexdump("libos", data, umin(repc, 32), 0);
		break;
	default:
		/* POST_EVENT, RC_TRIGGERED, MMU_FAULT_QUEUED, PERF_BRIDGELESS_INFO_UPDATE, GSP_SEND_USER_SHARED_DATA... :
		 * nouveau n'en fait rien ici (ou rien de plus que le journal) */
		slog("   GSP-RM : %s (%#x), %u octets : noté\n", fn_name(rpc->function), rpc->function, repc);
		hexdump("evt", data, umin(repc, 32), 0);
		break;
	}
}

/* ---- r535_gsp_get_static_info (nvkm_gsp_rpc_rd : la réponse attendue, politique RECV) ; ce que « copy » en garde :
 * les poignées internes (gsp->internal : nouveau y envoie ses demandes au sous-appareil) et les régions de la VRAM */
static struct {
	u32 hclient, hdevice, hsubdevice;
	u64 bar1_pde, bar2_pde, fb_length;
	u32 gpcs, tpcs, max_warps, l2_kb, bus_width; /* (le service les donne à ses clients) */
	char name[NV2080_GPU_MAX_NAME_STRING_LENGTH];
	u32 nregions;
	struct {
		u64 base, limit, reserved;
		u8 compressed, iso, protected_;
	} reg[NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_MAX_ENTRIES];
} SI;

static int get_static_info(void)
{
	GspStaticConfigInfo *req = rpc_get(NV_VGPU_MSG_FUNCTION_GET_GSP_STATIC_INFO, sizeof(*req));
	if (!req)
		return -1;
	struct nvfw_gsp_rpc *reply = 0;
	if (rpc_push(req, REPLY_RECV, sizeof(*req), &reply, 10000) < 0)
		return -1;
	if (reply->length < sizeof(*reply) + sizeof(GspStaticConfigInfo)) {
		slog("   réponse de %u octets, %u attendus : pas lue\n", reply->length,
		     (u32)(sizeof(*reply) + sizeof(GspStaticConfigInfo)));
		msg_dump(reply);
		free(reply);
		return -1;
	}
	const GspStaticConfigInfo *s = (const GspStaticConfigInfo *)reply->data;
	u32 gpcs = 0, tpcs = 0;
	for (u32 gpc = 0; gpc < MAX_GPC_COUNT; gpc++)
		if (s->gpcInfo.gpcMask & (1u << gpc)) {
			tpcs += (u32)__builtin_popcount(s->tpcInfo[gpc].tpcMask);
			gpcs++;
		}
	char name[NV2080_GPU_MAX_NAME_STRING_LENGTH + 1], sname[NV2080_GPU_MAX_NAME_STRING_LENGTH + 1];
	u32 k;
	for (k = 0; k < NV2080_GPU_MAX_NAME_STRING_LENGTH && s->gpuNameString[k]; k++)
		name[k] = s->gpuNameString[k] >= 32 && s->gpuNameString[k] < 127 ? (char)s->gpuNameString[k] : '?';
	name[k] = 0;
	for (k = 0; k < NV2080_GPU_MAX_NAME_STRING_LENGTH && s->gpuShortNameString[k]; k++)
		sname[k] = s->gpuShortNameString[k] >= 32 && s->gpuShortNameString[k] < 127 ? (char)s->gpuShortNameString[k]
											: '?';
	sname[k] = 0;
	slog("   GPU « %s » (« %s ») ; GPC : masque %08x -> %u GPC, %u TPC\n", name, sname, s->gpcInfo.gpcMask, gpcs,
	     tpcs);
	for (u32 gpc = 0; gpc < MAX_GPC_COUNT; gpc++)
		if (s->gpcInfo.gpcMask & (1u << gpc))
			slog("   GPC %u : TPC %08x, ZCULL %08x\n", gpc, s->tpcInfo[gpc].tpcMask, s->zcullInfo[gpc].zcullMask);
	slog("   poignées internes : client %08x, appareil %08x, sous-appareil %08x ; PDE BAR1 %lx, BAR2 %lx\n",
	     s->hInternalClient, s->hInternalDevice, s->hInternalSubdevice, (unsigned long)s->bar1PdeBase,
	     (unsigned long)s->bar2PdeBase);
	slog("   VRAM %lu Mo (fb_length), bus %u bits, type %u, FBIO %08x, FBP %08x, L2 %u Ko ; mobile %u, VBIOS %u "
	     "(%04x:%04x), SM : %u warps, %u SP\n", (unsigned long)(s->fb_length >> 20), s->fb_bus_width,
	     s->fb_ram_type, s->fbio_mask, s->fbp_mask, s->l2_cache_size >> 10, s->bIsMobile, s->bVbiosValid,
	     s->vbiosSubVendor, s->vbiosSubDevice, s->SM_info.maxWarpsPerSM, s->SM_info.maxSPPerSM);
	/* r535_gsp_get_static_info_fb */
	const NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_PARAMS *fb = &s->fbRegionInfoParams;
	u32 nr = umin(fb->numFBRegions, NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_MAX_ENTRIES);
	int last_usable = -1;
	for (u32 i = 0; i < nr; i++) {
		const NV2080_CTRL_CMD_FB_GET_FB_REGION_FB_REGION_INFO *r = &fb->fbRegion[i];
		slog("   région FB %u : %010lx .. %010lx réservé %lx perf %08x compr %u iso %u protégée %u\n", i,
		     (unsigned long)r->base, (unsigned long)r->limit, (unsigned long)r->reserved, r->performance,
		     r->supportCompressed, r->supportISO, r->bProtected);
		if (!r->reserved && !r->bProtected)
			last_usable = (int)i;
	}
	SI.hclient = s->hInternalClient;
	SI.hdevice = s->hInternalDevice;
	SI.hsubdevice = s->hInternalSubdevice;
	SI.bar1_pde = s->bar1PdeBase;
	SI.bar2_pde = s->bar2PdeBase;
	SI.fb_length = s->fb_length;
	SI.gpcs = gpcs;
	SI.tpcs = tpcs;
	SI.max_warps = s->SM_info.maxWarpsPerSM;
	SI.l2_kb = s->l2_cache_size >> 10;
	SI.bus_width = s->fb_bus_width;
	memcpy(SI.name, name, sizeof SI.name - 1);
	SI.nregions = nr;
	for (u32 i = 0; i < nr; i++) {
		const NV2080_CTRL_CMD_FB_GET_FB_REGION_FB_REGION_INFO *r = &fb->fbRegion[i];
		SI.reg[i].base = r->base;
		SI.reg[i].limit = r->limit;
		SI.reg[i].reserved = r->reserved;
		SI.reg[i].compressed = r->supportCompressed;
		SI.reg[i].iso = r->supportISO;
		SI.reg[i].protected_ = r->bProtected;
	}
	if (last_usable >= 0) /* (nouveau : rsvd_base en u32) */
		slog("   %u région(s) ; réservé en haut (rsvd_size = tas hors WPR - fin de la dernière utilisable) : %ld\n",
		     fb->numFBRegions, (long)(L.heap_addr - (u32)(fb->fbRegion[last_usable].limit + 1)));
	free(reply);
	return 0;
}

/* ---- l'arrêt (tu102_gsp_fini, sans mise en veille) */

/* r535_gsp_rpc_unloading_guest_driver(suspend = false), puis l'attente de r535_gsp_fini */
static int unload_guest_driver(void)
{
	rpc_unloading_guest_driver_v1F_07 *rpc =
		rpc_get(NV_VGPU_MSG_FUNCTION_UNLOADING_GUEST_DRIVER, sizeof(rpc_unloading_guest_driver_v1F_07));
	if (!rpc)
		return -1;
	rpc->bInPMTransition = 0;
	rpc->bGc6Entering = 0;
	rpc->newLevel = NV2080_CTRL_GPU_SET_POWER_STATE_GPU_LEVEL_0;
	int r = rpc_push(rpc, REPLY_RECV, 0, 0, 10000);
	long t0 = sys_time_ms();
	int t = fwait(FLCN_MAILBOX0, 0xffffffff, 0x80000000, 2000);
	slog("   UNLOADING_GUEST_DRIVER : réponse %s ; boîte 0 du GSP %08x : %s en %ld ms\n", r < 0 ? "ABSENTE" : "reçue",
	     frd(FLCN_MAILBOX0), t < 0 ? "PAS 0x80000000 après 2 s" : "0x80000000 (déchargé)", sys_time_ms() - t0);
	return r;
}

/* ---- le démarrage et l'arrêt de GSP-RM, communs à « gsp » et « copy » */
static struct fwsec fw_frts, fw_sb;
static int gs_frts_ran, gs_booter_tried, gs_running, gs_static_ok;
static long gs_t_init;

/* les étapes de « gsp » jusqu'à GSP-RM qui tourne (GSP_INIT_DONE) et ses informations statiques lues (dans SI) ->
 * 0, ou -1 (fail() dit l'étape). Le GPU doit être ouvert (open_gpu). Quoi qu'il arrive, gsp_shutdown() ensuite. */
static int gsp_boot(void)
{
	step("vérifications (Turing, WPR2 absent, GFW, falcon GSP arrêté), VBIOS, disposition de FRTS, chargeur");
	show_falcons("état de départ");
	{
		int p = fwsec_prepare("GSP-RM");
		if (p)
			return fail(p > 0 ? "WPR2 déjà en place : il faut un GPU tout juste allumé (ÉTEINDRE le PC, pas redémarrer)"
					  : "GPU pas prêt (GFW, falcon GSP), ou VBIOS, FWSEC ou chargeur des falcons inutilisable");
	}

	step("micrologiciels : GSP-RM (ELF), son chargeur RISC-V, booter_load, booter_unload");
	if (gsp_elf_load() < 0 || gsp_bootloader_load() < 0 || booter_ctor(&bt_load, FW_BOOTER_LOAD) < 0 ||
	    booter_ctor(&bt_unload, FW_BOOTER_UNLOAD) < 0)
		return fail("un micrologiciel manque ou est inattendu");

	step("FWSEC-FRTS et FWSEC-SB préparés (du VBIOS)");
	if (fwsec_build(&fw_frts, FWSEC_CMD_FRTS) < 0 || fwsec_build(&fw_sb, FWSEC_CMD_SB) < 0)
		return fail("FWSEC inutilisable");

	step("table radix3 de l'image de GSP-RM");
	if (radix3_build() < 0)
		return fail("radix3");

	step("arguments de libos : journaux (LOGINIT, LOGINTR, LOGRM), RMARGS, files partagées");
	if (libos_init() < 0)
		return fail("mémoire DMA");

	step("RPC mis en file avant le démarrage : GSP_SET_SYSTEM_INFO puis SET_REGISTRY (sans réponse)");
	if (set_system_info() < 0 || set_registry() < 0)
		return fail("RPC");
	show_queues("files");

	step("disposition de la VRAM (WPR2) et GspFwWprMeta");
	if (fb_layout() < 0 || wpr_meta_init() < 0)
		return fail("disposition");

	step("FWSEC-FRTS sur le falcon GSP (pose WPR2)");
	bus_master();
	slog("   --- écritures dans le GPU à partir d'ici ---\n");
	{
		gs_frts_ran = 1;
		int r = fwsec_run(&fw_frts);
		u32 err = rd(NV_FWSEC_ERR), lo = rd(NV_WPR2_LO), hi = rd(NV_WPR2_HI);
		slog("   FWSEC-FRTS : erreur (0x001438) %08x -> %04x ; WPR2 %08x .. %08x\n", err, err >> 16, lo, hi);
		if (r < 0 || (err >> 16) || !hi)
			return fail("FWSEC-FRTS");
	}

	step("falcon GSP remis à zéro (il repart en RISC-V), adresse de libos dans ses boîtes");
	if (xreset_eng(FALCON_GSP) < 0)
		return fail("remise à zéro du GSP");
	fwr(FLCN_MAILBOX0, (u32)g_libos.addr);
	fwr(FLCN_MAILBOX1, (u32)(g_libos.addr >> 32));
	show_falcons("après");

	step("booter_load sur SEC2 (boîtes : adresse de GspFwWprMeta)");
	gs_booter_tried = 1;
	if (booter_boot(&bt_load, (u32)g_meta.addr, (u32)(g_meta.addr >> 32)) < 0) {
		show_falcons("après");
		return fail("booter_load (boîte 0 du SEC2 pas à 0)");
	}
	show_falcons("après");
	slog("   WprMeta : vérifié %016lx, démarrages %lu\n", (unsigned long)((GspFwWprMeta *)g_meta.data)->verified,
	     (unsigned long)((GspFwWprMeta *)g_meta.data)->bootCount);

	step("GSP-RM : appVersion dans OS (0x110080), le cœur RISC-V tourne ?");
	fwr(FLCN_OS, boot_app_version);
	{
		u32 rv = frd(FLCN_RISCV_ACTIVE);
		slog("   OS <- %#x ; RISC-V (0x111240) %08x : %s\n", boot_app_version, rv, rv & 1 ? "actif" : "INACTIF");
		if (!(rv & 1))
			return fail("le cœur RISC-V du GSP ne tourne pas");
	}

	step("attente de GSP_INIT_DONE (10 s au plus ; séquenceur et autres messages traités en route)");
	{
		long t0 = sys_time_ms();
		if (msg_recv(NV_VGPU_MSG_EVENT_GSP_INIT_DONE, 0, 0, 10000) < 0)
			return fail("pas de GSP_INIT_DONE");
		gs_t_init = sys_time_ms() - t0;
		gs_running = 1;
		slog("   GSP_INIT_DONE en %ld ms\n", gs_t_init);
		show_queues("files");
	}

	step("GET_GSP_STATIC_INFO");
	if (get_static_info() < 0)
		return fail("GET_GSP_STATIC_INFO");
	gs_static_ok = 1;
	return 0;
}

/* en cas d'échec, avant l'arrêt : l'état des falcons et des files, les journaux de libos */
static void gsp_fail_dump(void)
{
	show_falcons("à l'échec");
	show_queues("à l'échec");
	dump_logs();
}

/* tu102_gsp_fini : r535_gsp_fini (si GSP-RM a démarré), puis toujours la remise à zéro du falcon GSP (le GSP ne lit
 * plus notre mémoire, rendue à la fin du process), FWSEC-SB et booter_unload -> 1 si tout s'est bien passé (WPR2
 * levé), 0 sinon ou s'il n'y avait rien à arrêter */
static int gsp_shutdown(void)
{
	if (!gs_booter_tried) {
		/* FWSEC-FRTS a posé WPR2 mais le GSP n'a pas été lancé : nouveau ne défait rien dans ce cas, nous non plus */
		if (gs_frts_ran)
			slog("   GSP-RM pas lancé : rien à arrêter (WPR2 reste en place)\n");
		return 0;
	}
	int ok = 1;
	if (gs_running) {
		step("arrêt : UNLOADING_GUEST_DRIVER");
		if (unload_guest_driver() < 0) {
			fail("UNLOADING_GUEST_DRIVER sans réponse");
			ok = 0;
		}
	}
	step("arrêt : remise à zéro du falcon GSP, FWSEC-SB");
	if (flcn_reset() < 0) {
		fail("remise à zéro du GSP");
		ok = 0;
	}
	show_falcons("GSP remis à zéro");
	{
		int r = fwsec_run(&fw_sb);
		u32 err = rd(NV_FWSEC_SB_ERR);
		slog("   FWSEC-SB : erreur (0x001454) %08x -> %04x\n", err, err & 0xffff);
		if (r < 0 || (err & 0xffff)) {
			fail("FWSEC-SB");
			ok = 0;
		}
	}
	step("arrêt : booter_unload sur SEC2 (boîtes 0xff 0xff), WPR2 levé ?");
	if (!rd(NV_WPR2_HI))
		slog("   WPR2 déjà levé : booter_unload pas lancé (comme nouveau)\n");
	else {
		int r = booter_boot(&bt_unload, 0xff, 0xff);
		u32 lo = rd(NV_WPR2_LO), hi = rd(NV_WPR2_HI);
		slog("   après booter_unload : WPR2 %08x .. %08x\n", lo, hi);
		if (r < 0 || hi) {
			fail("booter_unload : WPR2 toujours en place");
			ok = 0;
		}
	}
	show_falcons("à la fin");
	return ok;
}

/* le rappel de la fin, si WPR2 n'est pas levé */
static void wpr2_reminder(void)
{
	if (rd(NV_WPR2_HI))
		slog("WPR2 est encore en place (%08x .. %08x) : ÉTEINDRE le PC (pas redémarrer) avant un nouvel essai\n",
		     rd(NV_WPR2_LO), rd(NV_WPR2_HI));
}

/* ---- « nvgpu gsp » */
static int gsp(void)
{
	int o = open_gpu();
	if (o == 0 || o == -1)
		return o ? 1 : 0;
	int rc = 1, shut_ok = 0;
	long t_start = sys_time_ms();
	if (o < 0)
		goto out;
	gsp_boot();
	if (gfail[0])
		gsp_fail_dump();
	shut_ok = gsp_shutdown();
	if (gs_running && gs_static_ok && shut_ok && !gfail[0]) {
		slog("RÉUSSI : GSP-RM démarré (GSP_INIT_DONE en %ld ms), informations statiques lues, arrêté proprement "
		     "(WPR2 levé) ; %ld ms en tout\n", gs_t_init, sys_time_ms() - t_start);
		rc = 0;
	} else
		slog("ÉCHEC à l'étape %s%s\n", gfail[0] ? gfail : gstage,
		     gs_running ? " (GSP-RM avait démarré : GSP_INIT_DONE reçu)" : "");
	wpr2_reminder();
	if (tee)
		save_file(GSP_LOG_FILE, tee, tee_len);
out:
	close_gpu(rc, "de GSP-RM");
	return rc;
}
