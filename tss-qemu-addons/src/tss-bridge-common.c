/**
 *  ######  #####  #####
 *    ##    ##     ##
 *    ##    #####  #####
 *    ##       ##     ##
 *    ##    #####  #####
 *
 *          NOKIA
 *   Target SoC Simulator
 *
 * (C) 2025 Nokia
 * Licensed under the GNU General Public License v2.0 only
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * @file tss-bridge-common.c
 * @brief Common functions for TSS Bridge in QEMU
 * @authors Panu-Kristian Poiksalo, Jari L Makinen
 */

#include <fcntl.h>
#include <unistd.h>
#include <semaphore.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#include <unistd.h>
#include <sys/syscall.h>

#include "qemu-version.h"
#include "tss-bridge-common.h"
#include <tssunsafe.h>

void tss_bridge_startup(void) {
  static int not_yet_run = 1;

  if(not_yet_run) {
    printf("%s",TssGetBannerHeader());

    printf("\nWelcome to Nokia Target SoC Simulator release version %s\n", TssGetCoreVersion());
    printf("libtssapi v%s\n", TssGetCoreFullVersion());
    printf("Nokia TSS QEMU v%s\n", QEMU_FULL_VERSION);

      not_yet_run = 0;

      if (TssConnect("tss-qemu") != S_OK) {
          exit(1);
      }
  }
}

typedef struct tss_region_t {
  uint64_t ioaddr;
  uint64_t ioaddr_space;
  uint64_t mapaddr;
  uint64_t iosize;
  char name[256];
} tss_region_t;

tss_region_t tss_memory_region[256];
int tss_memory_regions = 0;

int register_tss_memory_region(uint64_t ioaddr_space, uint64_t ioaddr, uint64_t iosize,
                               uint64_t mapaddr, const char *name) {
  tss_memory_region[tss_memory_regions].ioaddr = ioaddr;
  tss_memory_region[tss_memory_regions].ioaddr_space = ioaddr_space;
  tss_memory_region[tss_memory_regions].mapaddr = mapaddr;
  tss_memory_region[tss_memory_regions].iosize = iosize;

  sprintf(tss_memory_region[tss_memory_regions].name, "%s", name);

  tss_memory_regions++;

  return 1;
}

FILE *devmem_output_file = NULL;

int tss_devmem_output(uint64_t addr, int width, uint64_t value) {
  if(!tss_machine_settings.tss_devmem_output_file[0]) return S_ERROR; // if output file is not defined, return immediately

  if(!devmem_output_file) {
      if((devmem_output_file = fopen(tss_machine_settings.tss_devmem_output_file, "w")) == NULL) {
          fprintf(stderr, "ERROR: opening file %s for write failed, exiting\n", tss_machine_settings.tss_devmem_output_file);
          exit(0);
      } else {
          atexit(tss_devmem_output_exit);
      }
  }

  fprintf(devmem_output_file, "/dropbox/devmem 0x%lx %d 0x%lx\n", addr, width * 8, value);
  fflush(devmem_output_file);
  return S_OK;
}

void tss_devmem_output_exit(void) {
    fclose(devmem_output_file);
}
