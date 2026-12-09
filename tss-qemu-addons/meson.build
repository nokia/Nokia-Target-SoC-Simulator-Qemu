# Main tss-qemu source files
tss_src_files = files(
  'src/tss-bridge-common.c',
  'src/tss-bridge.c',
  'src/tss-dtb-util.c',
  'src/tss-qemu-endpoint.c',
  'src/tss-pci-dev.c',
  'src/tss-pci-util.c',
  'src/tss-irq-be.c',
)

system_ss.add(tss_src_files)

# ARM virt-specific source must be attached to ARM hw arch set
if hw_arch.has_key('arm')
  hw_arch['arm'].add(when: 'CONFIG_ARM_VIRT', if_true: files('src/arm/virt-tss.c',
                                                             'src/arm/virt-tss-acpi-build.c',
                                                             'src/virt-tss-common.c'))
endif

# RISC-V virt-specific source must be attached to RISC-V hw arch set
if hw_arch.has_key('riscv')
  hw_arch['riscv'].add(when: 'CONFIG_RISCV_VIRT', if_true: files('src/riscv/virt-tss.c',
                                                             'src/virt-tss-common.c'))
  hw_arch['riscv'].add(when: 'CONFIG_ACPI', if_true: files('src/riscv/virt-tss-acpi-build.c'))
endif

# Test endpoint for functional tests
test_ep_files = files('tests/ft/test-endpoints/test-ep.c')
test_ep = executable('test-ep', test_ep_files, include_directories: [], link_with: [], dependencies: [], install: false)
