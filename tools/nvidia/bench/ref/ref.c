#include <stdio.h>
#include <stddef.h>
#include "/tmp/claude-0/-home-user-KorinOS/125fdb0a-0575-5fb8-ace6-cbb84d0128bf/scratchpad/linux/drivers/gpu/drm/nouveau/nvkm/subdev/gsp/rm/r535/nvrm/gsp.h"
#include "/tmp/claude-0/-home-user-KorinOS/125fdb0a-0575-5fb8-ace6-cbb84d0128bf/scratchpad/linux/drivers/gpu/drm/nouveau/nvkm/subdev/gsp/rm/r535/nvrm/rpcfn.h"
#include "/tmp/claude-0/-home-user-KorinOS/125fdb0a-0575-5fb8-ace6-cbb84d0128bf/scratchpad/linux/drivers/gpu/drm/nouveau/nvkm/subdev/gsp/rm/r535/nvrm/msgfn.h"
#define S(t) printf("sizeof(%s) = %zu\n", #t, sizeof(t))
#define O(t,f) printf("offsetof(%s, %s) = %zu\n", #t, #f, offsetof(t,f))
int main(void){
S(GspFwWprMeta); O(GspFwWprMeta,sysmemAddrOfSignature); O(GspFwWprMeta,gspFwRsvdStart); O(GspFwWprMeta,gspFwWprEnd); O(GspFwWprMeta,bootCount); O(GspFwWprMeta,partitionRpcAddr);O(GspFwWprMeta,lsUcodeVersion); O(GspFwWprMeta,gspFwHeapVfPartitionCount); O(GspFwWprMeta,verified);
S(msgqTxHeader); S(msgqRxHeader); S(MESSAGE_QUEUE_INIT_ARGUMENTS); O(MESSAGE_QUEUE_INIT_ARGUMENTS,cmdQueueOffset); S(GSP_SR_INIT_ARGUMENTS); S(GSP_ARGUMENTS_CACHED); O(GSP_ARGUMENTS_CACHED,srInitArguments); O(GSP_ARGUMENTS_CACHED,gpuInstance); O(GSP_ARGUMENTS_CACHED,profilerArgs);
S(LibosMemoryRegionInitArgument); O(LibosMemoryRegionInitArgument,kind); S(RM_RISCV_UCODE_DESC); O(RM_RISCV_UCODE_DESC,appVersion); O(RM_RISCV_UCODE_DESC,manifestOffset);O(RM_RISCV_UCODE_DESC,monitorDataOffset);O(RM_RISCV_UCODE_DESC,monitorCodeOffset);
S(BUSINFO); S(ACPI_METHOD_DATA); S(GSP_VF_INFO); S(GspSystemInfo); O(GspSystemInfo,maxUserVa); O(GspSystemInfo,pciConfigMirrorBase); O(GspSystemInfo,oorArch); O(GspSystemInfo,clPdbProperties); O(GspSystemInfo,Chipset); O(GspSystemInfo,FHBBusInfo); O(GspSystemInfo,acpiMethodData); O(GspSystemInfo,hypervisorType); O(GspSystemInfo,sysTimerOffsetNs); O(GspSystemInfo,gspVFInfo);
S(PACKED_REGISTRY_ENTRY); S(PACKED_REGISTRY_TABLE); S(rpc_unloading_guest_driver_v1F_07); O(rpc_unloading_guest_driver_v1F_07,newLevel); S(rpc_os_error_log_v17_00); S(rpc_run_cpu_sequencer_v17_00); O(rpc_run_cpu_sequencer_v17_00,commandBuffer);
S(GSP_SEQUENCER_BUFFER_CMD);
S(NV2080_CTRL_CMD_FB_GET_FB_REGION_FB_REGION_INFO); S(NV2080_CTRL_CMD_FB_GET_FB_REGION_INFO_PARAMS);
S(GspStaticConfigInfo); O(GspStaticConfigInfo,gidInfo); O(GspStaticConfigInfo,gpcInfo); O(GspStaticConfigInfo,tpcInfo); O(GspStaticConfigInfo,SKUInfo); O(GspStaticConfigInfo,fbRegionInfoParams); O(GspStaticConfigInfo,computeBranding); O(GspStaticConfigInfo,sriovCaps); O(GspStaticConfigInfo,engineCaps); O(GspStaticConfigInfo,SM_info); O(GspStaticConfigInfo,fb_length); O(GspStaticConfigInfo,l2_cache_size); O(GspStaticConfigInfo,gpuNameString); O(GspStaticConfigInfo,bIsMobile); O(GspStaticConfigInfo,bar1PdeBase); O(GspStaticConfigInfo,bar2PdeBase); O(GspStaticConfigInfo,vbiosSubVendor); O(GspStaticConfigInfo,displaylessMaxPixels); O(GspStaticConfigInfo,hInternalClient); O(GspStaticConfigInfo,hInternalSubdevice); O(GspStaticConfigInfo,bIsGpuUefi);
S(rpc_message_header_v03_00); O(GSP_MSG_QUEUE_ELEMENT,rpc);
printf("fn UNLOADING %d STATIC %d CONT %d SYSINFO %d REG %d\n", NV_VGPU_MSG_FUNCTION_UNLOADING_GUEST_DRIVER, NV_VGPU_MSG_FUNCTION_GET_GSP_STATIC_INFO, NV_VGPU_MSG_FUNCTION_CONTINUATION_RECORD, NV_VGPU_MSG_FUNCTION_GSP_SET_SYSTEM_INFO, NV_VGPU_MSG_FUNCTION_SET_REGISTRY);
printf("ev INIT_DONE %x SEQ %x OSERR %x LIBOS %x NUM %x\n", NV_VGPU_MSG_EVENT_GSP_INIT_DONE, NV_VGPU_MSG_EVENT_GSP_RUN_CPU_SEQUENCER, NV_VGPU_MSG_EVENT_OS_ERROR_LOG, NV_VGPU_MSG_EVENT_UCODE_LIBOS_PRINT, NV_VGPU_MSG_EVENT_NUM_EVENTS);
printf("NUM_FUNCTIONS %d\n", NV_VGPU_MSG_FUNCTION_NUM_FUNCTIONS);
return 0;}
