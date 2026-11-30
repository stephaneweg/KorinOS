"""gen_loader.py : les tables et les trampolines du chargeur de Vulkan de VkKit (vkloader_gen.h, inclus par
tools/mesa/vkkit/vkloader.c ; docs/etude/VULKAN.md, etape 6), depuis vulkan_core.h :

  * les fonctions d'appareil physique (premier argument VkPhysicalDevice) : leurs noms, tries (vkl_pd_names,
    VKL_PD_<nom> = leur rang), et pour chacune un trampoline : le VkPhysicalDevice du chargeur -> le pilote de ce GPU,
    sa fonction (prise a la creation de l'instance), avec le VkPhysicalDevice du pilote ;
  * les fonctions d'appareil (premier argument VkDevice, VkQueue, VkCommandBuffer) : leurs noms, tries
    (vkl_dev_names, VKL_DEV_<nom>), et un trampoline qui lit le premier mot de l'objet (le chargeur y met sa table,
    struct vkl_device, a la creation de l'appareil, de ses files et de ses tampons de commandes), comme le chargeur
    de Khronos.

Les fonctions que vkloader.c ecrit a la main (SPECIAL_*) ont leur rang et leur nom, pas de trampoline genere.

    python3 -I tools/mesa/vkkit/gen_loader.py <include>/vulkan/vulkan_core.h vkloader_gen.h
"""
import re
import sys

PROTO = re.compile(r"VKAPI_ATTR\s+([\w\s\*]+?)\s+VKAPI_CALL\s+(vk\w+)\s*\(([^;]*?)\)\s*;", re.S)
DEV_TYPES = ("VkDevice", "VkQueue", "VkCommandBuffer")
# (vkloader.c : surfaces a traduire, appareil a creer, couches)
SPECIAL_PD = {
    "vkCreateDevice", "vkEnumerateDeviceLayerProperties",
    "vkGetPhysicalDeviceSurfaceSupportKHR", "vkGetPhysicalDeviceSurfaceCapabilitiesKHR",
    "vkGetPhysicalDeviceSurfaceFormatsKHR", "vkGetPhysicalDeviceSurfacePresentModesKHR",
    "vkGetPhysicalDeviceSurfaceCapabilities2KHR", "vkGetPhysicalDeviceSurfaceFormats2KHR",
    "vkGetPhysicalDevicePresentRectanglesKHR", "vkGetPhysicalDeviceSurfaceCapabilities2EXT",
}
# (vkloader.c : la table du chargeur a mettre dans les objets, surfaces et objets du chargeur a traduire)
SPECIAL_DEV = {
    "vkGetDeviceProcAddr", "vkDestroyDevice", "vkGetDeviceQueue", "vkGetDeviceQueue2", "vkAllocateCommandBuffers",
    "vkCreateSwapchainKHR", "vkCreateSharedSwapchainsKHR", "vkGetDeviceGroupSurfacePresentModesKHR",
    "vkSetDebugUtilsObjectNameEXT", "vkSetDebugUtilsObjectTagEXT", "vkDebugMarkerSetObjectNameEXT",
    "vkDebugMarkerSetObjectTagEXT",
}


def split_params(params):
    params = " ".join(params.split())
    if params in ("", "void"):
        return []
    return [p.strip() for p in params.split(",")]


def arg_name(p):
    p = re.sub(r"\[[^\]]*\]", "", p).strip()	# float blendConstants[4]
    return re.findall(r"\w+", p)[-1]


def arg_type(p):
    return p[:p.rindex(arg_name(p))].strip()


def main():
    src, out = sys.argv[1], sys.argv[2]
    text = open(src, encoding="utf-8").read()
    pd, dev = {}, {}
    for ret, name, params in PROTO.findall(text):
        ps = split_params(params)
        if not ps:
            continue
        t = arg_type(ps[0])
        ret = " ".join(ret.split())
        if t == "VkPhysicalDevice":
            pd.setdefault(name, (ret, ps))
        elif t in DEV_TYPES:
            dev.setdefault(name, (ret, ps))
    for s in SPECIAL_PD:
        assert s in pd, s
    for s in SPECIAL_DEV:
        assert s in dev, s
    pdn, devn = sorted(pd), sorted(dev)
    # (deux parties : les noms et les rangs, puis, avec VKL_TRAMPOLINES, les trampolines : vkloader.c l'inclut deux
    # fois, avant et apres ses structures)
    o = ["/* vkloader_gen.h : produit par tools/mesa/vkkit/gen_loader.py depuis vulkan_core.h ; ne pas retoucher. */",
         "#ifndef VKL_TRAMPOLINES", "#define VKL_NPD %d" % len(pdn), "#define VKL_NDEV %d" % len(devn)]
    for i, n in enumerate(pdn):
        o.append("#define VKL_PD_%s %d" % (n, i))
    for i, n in enumerate(devn):
        o.append("#define VKL_DEV_%s %d" % (n, i))
    o.append("static const char *const vkl_pd_names[VKL_NPD] = {")
    o += ["\t\"%s\"," % n for n in pdn]
    o.append("};")
    o.append("static const char *const vkl_dev_names[VKL_NDEV] = {")
    o += ["\t\"%s\"," % n for n in devn]
    o.append("};")
    o.append("#else")
    for n in pdn:
        if n in SPECIAL_PD:
            continue
        ret, ps = pd[n]
        args = ["p_->handle"] + [arg_name(p) for p in ps[1:]]
        call = "((PFN_%s) vkl_pd_fn (p_, VKL_PD_%s)) (%s)" % (n, n, ", ".join(args))
        o.append("static VKAPI_ATTR %s VKAPI_CALL vkl_t_%s (%s)\n{\n\tconst struct vkl_pdev *p_ = (const struct vkl_pdev *) %s;"
                 "\n\t%s%s;\n}" % (ret, n, ", ".join(ps), arg_name(ps[0]), "" if ret == "void" else "return ", call))
    for n in devn:
        if n in SPECIAL_DEV:
            continue
        ret, ps = dev[n]
        args = [arg_name(p) for p in ps]
        call = "((PFN_%s) vkl_dev_fn (%s, VKL_DEV_%s)) (%s)" % (n, args[0], n, ", ".join(args))
        o.append("static VKAPI_ATTR %s VKAPI_CALL vkl_t_%s (%s)\n{\n\t%s%s;\n}"
                 % (ret, n, ", ".join(ps), "" if ret == "void" else "return ", call))
    o.append("static const PFN_vkVoidFunction vkl_pd_tramp[VKL_NPD] = {")
    o += ["\t%s," % ("NULL" if n in SPECIAL_PD else "(PFN_vkVoidFunction) vkl_t_" + n) for n in pdn]
    o.append("};")
    o.append("static const PFN_vkVoidFunction vkl_dev_tramp[VKL_NDEV] = {")
    o += ["\t%s," % ("NULL" if n in SPECIAL_DEV else "(PFN_vkVoidFunction) vkl_t_" + n) for n in devn]
    o.append("};")
    o.append("#endif")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(o) + "\n")
    print("%s : %d fonctions d'appareil physique, %d d'appareil" % (out, len(pdn), len(devn)))


if __name__ == "__main__":
    main()
