/*
 * QEMU host TSS shared memory backend
 * Derived from QEMU POSIX shared memory backend (introduced in QEMU 9)
 * 
 * Copyright (C) 2024 Red Hat Inc
 * Copyright (C) 2025 Nokia
 *
 * Authors:
 *   Stefano Garzarella <sgarzare@redhat.com>
 *   Oskari Heinonen <oskari.heinonen@nokia.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2 or later.
 * See the COPYING file in the top-level directory.
 */

// TSS_BRIDGE

#include "qemu/osdep.h"
#include "sysemu/hostmem.h"
#include "qapi/error.h"
#include "qapi/visitor.h"
#include "qemu/module.h"

#include "tssunsafe.h"
#include "tss-bridge-common.h"

static bool
shm_backend_memory_alloc(HostMemoryBackend *backend, Error **errp)
{
    const char *shm_file_name = NULL;
    g_autofree char *backend_name = NULL;
    HostMemoryBackendTssShm *tss_backend = MEMORY_BACKEND_TSS_SHM(backend);
    uint32_t ram_flags;
    int fd, oflag;
    mode_t mode;

    tss_bridge_startup();

    if (!backend->size) {
        error_setg(errp, "can't create shm backend with size 0");
        return false;
    }

    if (!backend->share) {
        error_setg(errp, "can't create shm backend with `share=off`");
        return false;
    }

    backend_name = host_memory_backend_get_name(backend);
    TssSharedDataBlock *tss_shm_block = TssUnsafeGetSharedDataBlockByName(backend_name);

    if (!tss_shm_block || strlen(tss_shm_block->sharedMemoryFileName) == 0) {
        error_setg(errp, "Failed to get TSS shared memory file name for '%s'", backend_name);
        return false;
    }
    shm_file_name = tss_shm_block->sharedMemoryFileName;

    // Use TSS base address of shm block if user didn't provide qemu-address
    if (tss_backend->map_address == 0) {
        tss_backend->map_address = tss_shm_block->baseAddress;
    }

    // From tss-core tsssharedmem.c: #define SHARED_FILE_PERMISSIONS 0666
    mode = 0666;
    oflag = O_SYNC;
    ram_flags = RAM_SHARED;
    ram_flags |= backend->reserve ? 0 : RAM_NORESERVE;  // ???

    if (tss_backend->read_only) {
        oflag |= O_RDONLY;
        ram_flags |= (RAM_READONLY | RAM_READONLY_FD);
    } else {
        oflag |= O_RDWR;
    }

    fd = shm_open(shm_file_name, oflag, mode);
    if (fd < 0) {
        error_setg_errno(errp, errno,
                         "failed to open POSIX shared memory '%s'", shm_file_name);
        return false;
    }

    Error *local_err = NULL;
    bool success = memory_region_init_ram_from_fd(&backend->mr, OBJECT(backend),
                                                  backend_name, backend->size,
                                                  ram_flags, fd, 0, errp);
    if (!success) {
        close(fd);
        error_propagate(errp, local_err);
    }

    return true;
}

static void
shm_backend_instance_init(Object *obj)
{
    HostMemoryBackendTssShm *m = MEMORY_BACKEND_TSS_SHM(obj);

    MEMORY_BACKEND(m)->share = true;
    m->map_address = 0;
    m->read_only = false;
}

static void
set_map_address_prop(Object *obj, Visitor *v, const char *name,
                      void *opaque, Error **errp)
{
    HostMemoryBackendTssShm *s = MEMORY_BACKEND_TSS_SHM(obj);
    uint64_t value;

    visit_type_uint64(v, name, &value, errp);
    s->map_address = value;
}

static void
set_uio_group_prop(Object *obj, Visitor *v, const char *name,
                   void *opaque, Error **errp)
{
    HostMemoryBackendTssShm *s = MEMORY_BACKEND_TSS_SHM(obj);
    uint64_t value;

    visit_type_uint64(v, name, &value, errp);
    s->uio_access = true;
    s->uio_group = (int)value;   
}

static void
set_read_only_prop(Object *obj, bool value, Error **errp)
{
    HostMemoryBackendTssShm *s = MEMORY_BACKEND_TSS_SHM(obj);
    s->read_only = value;
}

static void
shm_backend_class_init(ObjectClass *oc, void *data)
{
    HostMemoryBackendClass *bc = MEMORY_BACKEND_CLASS(oc);

    bc->alloc = shm_backend_memory_alloc;

    object_class_property_add(oc, "qemu-address", "uint64_t",
                              NULL, set_map_address_prop, NULL, NULL);
    object_class_property_set_description(oc, "qemu-address",
                                          "Base address of the shared memory in QEMU physical adress space.");

    object_class_property_add_bool(oc, "read-only", NULL, set_read_only_prop);
    object_class_property_set_description(oc, "read-only", "Whether the memory is read-only");
    object_class_property_add(oc, "uio-group", "int",
                              NULL, set_uio_group_prop, NULL, NULL);
    object_class_property_set_description(oc, "uio-group",
                                          "Create dtb for uioX access");
}

static const TypeInfo shm_backend_info = {
    .name = TYPE_MEMORY_BACKEND_TSS_SHM,
    .parent = TYPE_MEMORY_BACKEND,
    .instance_init = shm_backend_instance_init,
    .class_init = shm_backend_class_init,
    .instance_size = sizeof(HostMemoryBackendTssShm),
};

static void register_types(void)
{
    type_register_static(&shm_backend_info);
}

type_init(register_types);
