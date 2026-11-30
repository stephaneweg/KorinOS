/* rmobj.h - inclus par nvgpu.c après gsp.h (ses RPC : rpc_get, rpc_push, la file de messages) : les objets de RM,
 * créés, commandés et libérés chez GSP-RM comme nouveau le fait en client de GSP (Linux, drivers/gpu/drm/nouveau/
 * nvkm/subdev/gsp/rm/r535) :
 *	alloc.c   r535_gsp_rpc_rm_alloc_get / _push / _free (GSP_RM_ALLOC, FREE)
 *	ctrl.c    r535_gsp_rpc_rm_ctrl_get / _push (GSP_RM_CONTROL)
 *	client.c  r535_gsp_client_ctor (NV01_ROOT) ; device.c : r535_gsp_device_ctor, _subdevice_ctor
 * Les structures : r535/nvrm/alloc.h, ctrl.h, client.h, device.h (extraits des en-têtes de NVIDIA,
 * open-gpu-kernel-modules 535.113.01), tailles vérifiées plus bas (NVRM_ASSERT, recompilé contre ces en-têtes).
 * Servira aussi au service de l'étape 4 : rien ici ne dépend de « copy ». */

typedef NvU32 NvV32;

typedef struct rpc_gsp_rm_alloc_v03_00 {
	NvHandle hClient;
	NvHandle hParent;
	NvHandle hObject;
	NvU32 hClass;
	NvU32 status;
	NvU32 paramsSize;
	NvU32 flags;
	NvU8 reserved[4];
	NvU8 params[];
} rpc_gsp_rm_alloc_v03_00;

typedef struct NVOS00_PARAMETERS_v03_00 {
	NvHandle hRoot;
	NvHandle hObjectParent;
	NvHandle hObjectOld;
	NvV32 status;
} NVOS00_PARAMETERS_v03_00;

typedef struct rpc_free_v03_00 {
	NVOS00_PARAMETERS_v03_00 params;
} rpc_free_v03_00;

typedef struct rpc_gsp_rm_control_v03_00 {
	NvHandle hClient;
	NvHandle hObject;
	NvU32 cmd;
	NvU32 status;
	NvU32 paramsSize;
	NvU32 flags;
	NvU8 params[];
} rpc_gsp_rm_control_v03_00;

/* client.h, device.h */
#define NV01_ROOT (0x0U)
#define NV01_DEVICE_0 (0x80U)
#define NV20_SUBDEVICE_0 (0x2080U)
#define NV_PROC_NAME_MAX_LENGTH 100U

typedef struct NV0000_ALLOC_PARAMETERS {
	NvHandle hClient;
	NvU32 processID;
	char processName[NV_PROC_NAME_MAX_LENGTH];
} NV0000_ALLOC_PARAMETERS;

typedef struct NV0080_ALLOC_PARAMETERS {
	NvU32 deviceId;
	NvHandle hClientShare;
	NvHandle hTargetClient;
	NvHandle hTargetDevice;
	NvV32 flags;
	NV_DECLARE_ALIGNED(NvU64 vaSpaceSize, 8);
	NV_DECLARE_ALIGNED(NvU64 vaStartInternal, 8);
	NV_DECLARE_ALIGNED(NvU64 vaLimitInternal, 8);
	NvV32 vaMode;
} NV0080_ALLOC_PARAMETERS;

typedef struct NV2080_ALLOC_PARAMETERS {
	NvU32 subDeviceId;
} NV2080_ALLOC_PARAMETERS;

NVRM_ASSERT(sizeof(rpc_gsp_rm_alloc_v03_00) == 32);
NVRM_ASSERT(offsetof(rpc_gsp_rm_alloc_v03_00, status) == 16);
NVRM_ASSERT(offsetof(rpc_gsp_rm_alloc_v03_00, params) == 32);
NVRM_ASSERT(sizeof(NVOS00_PARAMETERS_v03_00) == 16);
NVRM_ASSERT(sizeof(rpc_free_v03_00) == 16);
NVRM_ASSERT(sizeof(rpc_gsp_rm_control_v03_00) == 24);
NVRM_ASSERT(offsetof(rpc_gsp_rm_control_v03_00, status) == 12);
NVRM_ASSERT(offsetof(rpc_gsp_rm_control_v03_00, params) == 24);
NVRM_ASSERT(sizeof(NV0000_ALLOC_PARAMETERS) == 108);
NVRM_ASSERT(sizeof(NV0080_ALLOC_PARAMETERS) == 56);
NVRM_ASSERT(offsetof(NV0080_ALLOC_PARAMETERS, vaSpaceSize) == 24);
NVRM_ASSERT(offsetof(NV0080_ALLOC_PARAMETERS, vaMode) == 48);
NVRM_ASSERT(sizeof(NV2080_ALLOC_PARAMETERS) == 4);

/* les poignées que nouveau donne à ses objets (rm/handles.h) */
#define NVKM_RM_CLIENT(id) (0xc1d00000 | (id))
#define NVKM_RM_DEVICE 0xde1d0000
#define NVKM_RM_SUBDEVICE 0x5d1d0000
#define NVKM_RM_VASPACE 0x90f10000
#define NVKM_RM_CHAN(chid) (0xf1f00000 | (chid))

/* un objet de RM (nvkm_gsp_object) : son client, son parent, sa poignée ; live tant qu'il existe chez GSP-RM */
struct rmobj {
	u32 hclient, hparent, handle, cls;
	const char *name;
	int live;
};

/* quelques statuts de RM (nvstatuscodes.h), pour le journal */
static const char *rm_status_name(u32 s)
{
	switch (s) {
	case 0x00: return "NV_OK";
	case 0x1a: return "NV_ERR_INSUFFICIENT_RESOURCES";
	case 0x1b: return "NV_ERR_INSUFFICIENT_PERMISSIONS";
	case 0x1e: return "NV_ERR_INVALID_ADDRESS";
	case 0x1f: return "NV_ERR_INVALID_ARGUMENT";
	case 0x21: return "NV_ERR_INVALID_CHANNEL";
	case 0x22: return "NV_ERR_INVALID_CLASS";
	case 0x23: return "NV_ERR_INVALID_CLIENT";
	case 0x24: return "NV_ERR_INVALID_COMMAND";
	case 0x26: return "NV_ERR_INVALID_DEVICE";
	case 0x29: return "NV_ERR_INVALID_FLAGS";
	case 0x2c: return "NV_ERR_INVALID_INDEX";
	case 0x2e: return "NV_ERR_INVALID_LIMIT";
	case 0x31: return "NV_ERR_INVALID_OBJECT";
	case 0x33: return "NV_ERR_INVALID_OBJECT_HANDLE";
	case 0x34: return "NV_ERR_INVALID_OBJECT_NEW";
	case 0x35: return "NV_ERR_INVALID_OBJECT_OLD";
	case 0x36: return "NV_ERR_INVALID_OBJECT_PARENT";
	case 0x37: return "NV_ERR_INVALID_OFFSET";
	case 0x38: return "NV_ERR_INVALID_OPERATION";
	case 0x3a: return "NV_ERR_INVALID_PARAM_STRUCT";
	case 0x3b: return "NV_ERR_INVALID_PARAMETER";
	case 0x40: return "NV_ERR_INVALID_STATE";
	case 0x4f: return "NV_ERR_NO_FREE_FIFOS";
	case 0x51: return "NV_ERR_NO_MEMORY";
	case 0x55: return "NV_ERR_NOT_READY";
	case 0x56: return "NV_ERR_NOT_SUPPORTED";
	case 0x57: return "NV_ERR_OBJECT_NOT_FOUND";
	case 0x5b: return "NV_ERR_OUT_OF_RANGE";
	case 0x5f: return "NV_ERR_PROTECTION_FAULT";
	case 0x65: return "NV_ERR_TIMEOUT";
	case 0x66: return "NV_ERR_TIMEOUT_RETRY";
	case 0x6b: return "NV_ERR_PRIV_SEC_VIOLATION";
	case 0xffff: return "NV_ERR_GENERIC";
	default: return "?";
	}
}

/* les paramètres, en hexadécimal au journal (au plus max octets) */
static void rm_dump(const char *what, const void *p, u32 len, u32 max)
{
	hexdump(what, p, umin(len, max), 0);
	if (len > max)
		slog("   %s : (%u octets de plus pas montrés)\n", what, len - max);
}

/* r535_gsp_rpc_rm_alloc_get + _push : l'objet o (poignée handle, classe cls) sous parent, chez le client hclient ;
 * params (psize octets) recopiés dans le RPC, la réponse de RM (ses paramètres en retour) recopiée dans params ->
 * 0, -1 (le RPC a échoué, ou RM rend un statut : au journal) */
static int rm_alloc(struct rmobj *o, u32 hclient, u32 hparent, u32 handle, u32 cls, void *params, u32 psize,
		    const char *name)
{
	o->hclient = hclient;
	o->hparent = hparent;
	o->handle = handle;
	o->cls = cls;
	o->name = name;
	o->live = 0;
	rpc_gsp_rm_alloc_v03_00 *rpc = rpc_get(NV_VGPU_MSG_FUNCTION_GSP_RM_ALLOC, sizeof(*rpc) + psize);
	if (!rpc)
		return -1;
	rpc->hClient = hclient;
	rpc->hParent = hparent;
	rpc->hObject = handle;
	rpc->hClass = cls;
	rpc->status = 0;
	rpc->paramsSize = psize;
	if (psize)
		memcpy(rpc->params, params, psize);
	if (!rpc_quiet)
		slog("   RM_ALLOC %s : client %08x, parent %08x, objet %08x, classe %#06x, %u octets de paramètres\n", name,
		     hclient, hparent, handle, cls, psize);
	if (psize && (!rpc_quiet || verbose))
		rm_dump("params", params, psize, verbose ? 4096 : 128);
	struct nvfw_gsp_rpc *reply = 0;
	if (rpc_push(rpc, REPLY_RECV, sizeof(*rpc), &reply, 5000) < 0) {
		slog("   RM_ALLOC %s : pas de réponse utilisable de GSP-RM\n", name);
		return -1;
	}
	int rc = -1;
	if (reply->length < sizeof(*reply) + sizeof(*rpc)) {
		slog("   RM_ALLOC %s : réponse de %u octets, trop courte\n", name, reply->length);
		msg_dump(reply);
		goto out;
	}
	const rpc_gsp_rm_alloc_v03_00 *r = (const rpc_gsp_rm_alloc_v03_00 *)reply->data;
	u32 back = reply->length - (u32)(sizeof(*reply) + sizeof(*rpc));
	if (r->status) {
		slog("   RM_ALLOC %s : RM rend %#x (%s)\n", name, r->status, rm_status_name(r->status));
		goto out;
	}
	if (r->hObject != handle || r->hClass != cls)
		slog("   RM_ALLOC %s : la réponse dit objet %08x, classe %#x (inattendu, continué)\n", name, r->hObject,
		     r->hClass);
	if (psize && back >= psize)
		memcpy(params, r->params, psize);
	if (!rpc_quiet)
		slog("   RM_ALLOC %s : fait (statut 0, %u octets de paramètres en retour)\n", name, back);
	o->live = 1;
	rc = 0;
out:
	free(reply);
	return rc;
}

/* r535_gsp_rpc_rm_free : FREE (hRoot = le client, hObjectParent = 0, hObjectOld = l'objet), réponse attendue ;
 * GSP-RM libère aussi ses enfants -> 0, -1 */
static int rm_free(struct rmobj *o)
{
	if (!o->live)
		return 0;
	o->live = 0;
	rpc_free_v03_00 *rpc = rpc_get(NV_VGPU_MSG_FUNCTION_FREE, sizeof(*rpc));
	if (!rpc)
		return -1;
	rpc->params.hRoot = o->hclient;
	rpc->params.hObjectParent = 0;
	rpc->params.hObjectOld = o->handle;
	if (!rpc_quiet)
		slog("   FREE %s : client %08x, objet %08x\n", o->name, o->hclient, o->handle);
	struct nvfw_gsp_rpc *reply = 0;
	if (rpc_push(rpc, REPLY_RECV, sizeof(*rpc), &reply, 5000) < 0) {
		slog("   FREE %s : pas de réponse utilisable de GSP-RM\n", o->name);
		return -1;
	}
	int rc = 0;
	if (reply->length >= sizeof(*reply) + sizeof(*rpc)) {
		const rpc_free_v03_00 *r = (const rpc_free_v03_00 *)reply->data;
		if (r->params.status) {
			slog("   FREE %s : RM rend %#x (%s)\n", o->name, r->params.status, rm_status_name(r->params.status));
			rc = -1;
		}
	}
	free(reply);
	return rc;
}

/* r535_gsp_rpc_rm_ctrl_get + _push : la commande cmd sur l'objet (client, objet) ; params (psize octets) envoyés,
 * et la réponse de RM recopiée dedans -> 0, -1 (statut de RM au journal). nouveau ne lit pas le statut d'une
 * commande sans retour (nvkm_gsp_rm_ctrl_wr) ; ici il est toujours lu et dit. */
static int rm_ctrl(u32 hclient, u32 hobject, u32 cmd, void *params, u32 psize, const char *name)
{
	rpc_gsp_rm_control_v03_00 *rpc = rpc_get(NV_VGPU_MSG_FUNCTION_GSP_RM_CONTROL, sizeof(*rpc) + psize);
	if (!rpc)
		return -1;
	rpc->hClient = hclient;
	rpc->hObject = hobject;
	rpc->cmd = cmd;
	rpc->status = 0;
	rpc->paramsSize = psize;
	if (psize)
		memcpy(rpc->params, params, psize);
	if (!rpc_quiet)
		slog("   RM_CONTROL %s (%#010x) : client %08x, objet %08x, %u octets de paramètres\n", name, cmd, hclient,
		     hobject, psize);
	if (psize && (!rpc_quiet || verbose))
		rm_dump("params", params, psize, verbose ? 4096 : 64);
	struct nvfw_gsp_rpc *reply = 0;
	if (rpc_push(rpc, REPLY_RECV, sizeof(*rpc), &reply, 5000) < 0) {
		slog("   RM_CONTROL %s : pas de réponse utilisable de GSP-RM\n", name);
		return -1;
	}
	int rc = -1;
	if (reply->length < sizeof(*reply) + sizeof(*rpc)) {
		slog("   RM_CONTROL %s : réponse de %u octets, trop courte\n", name, reply->length);
		msg_dump(reply);
		goto out;
	}
	const rpc_gsp_rm_control_v03_00 *r = (const rpc_gsp_rm_control_v03_00 *)reply->data;
	u32 back = reply->length - (u32)(sizeof(*reply) + sizeof(*rpc));
	if (r->status) {
		slog("   RM_CONTROL %s : RM rend %#x (%s)\n", name, r->status, rm_status_name(r->status));
		goto out;
	}
	if (psize) {
		if (back < psize)
			slog("   RM_CONTROL %s : %u octets en retour pour %u (le reste laissé tel quel)\n", name, back, psize);
		memcpy(params, r->params, umin(back, psize));
	}
	if (!rpc_quiet)
		slog("   RM_CONTROL %s : fait (statut 0, %u octets en retour)\n", name, back);
	rc = 0;
out:
	free(reply);
	return rc;
}

/* nvkm_gsp_client_device_ctor : un client (NV01_ROOT, processID ~0 comme nouveau), son appareil (NV01_DEVICE_0,
 * hClientShare = le client) et son sous-appareil (NV20_SUBDEVICE_0, paramètres à zéro) */
struct rmdev {
	struct rmobj client, device, subdevice;
};

static int rm_client_device_ctor(struct rmdev *d, u32 id)
{
	const u32 h = NVKM_RM_CLIENT(id);
	NV0000_ALLOC_PARAMETERS c;
	memset(&c, 0, sizeof c);
	c.hClient = h;
	c.processID = ~0u;
	if (rm_alloc(&d->client, h, h, h, NV01_ROOT, &c, sizeof c, "client (NV01_ROOT)") < 0)
		return -1;
	NV0080_ALLOC_PARAMETERS dv;
	memset(&dv, 0, sizeof dv);
	dv.hClientShare = h;
	if (rm_alloc(&d->device, h, h, NVKM_RM_DEVICE, NV01_DEVICE_0, &dv, sizeof dv, "appareil (NV01_DEVICE_0)") < 0)
		return -1;
	NV2080_ALLOC_PARAMETERS sd;
	memset(&sd, 0, sizeof sd);
	if (rm_alloc(&d->subdevice, h, NVKM_RM_DEVICE, NVKM_RM_SUBDEVICE, NV20_SUBDEVICE_0, &sd, sizeof sd,
		     "sous-appareil (NV20_SUBDEVICE_0)") < 0)
		return -1;
	return 0;
}

/* r535_gsp_device_dtor puis nvkm_gsp_client_dtor : le sous-appareil, l'appareil, le client */
static int rm_client_device_dtor(struct rmdev *d)
{
	int r = 0;
	r |= rm_free(&d->subdevice);
	r |= rm_free(&d->device);
	r |= rm_free(&d->client);
	return r ? -1 : 0;
}

/* les messages arrivés sans être demandés (événements, erreurs) : traités tout de suite, sans attendre */
static void gsp_poll_events(void)
{
	while (msgq_ptr && *msgq.rptr != *msgq.wptr)
		if (msg_recv(0, 0, 0, 1000) < 0)
			break;
}
