#! /usr/bin/env python3

import argparse
import random
import os

def generate_command_script(rw, base_addr, size, width, aligned, output_file, mode="w", seed=1):
    """
    Generates a sequence of devmem commands in a script to write random values to a specified memory region.

    Args:
        rw (str): 'r' for read commands or 'w' for write commands.
        base_addr (int): Base address of the memory region.
        size (int): Size of the memory region in bytes.
        width (int): Width of the memory writes in bits (8, 16, 32, 64, 128).
        aligned (bool): If True, ensures that each device memory write is aligned to the specified width.
                        If False, writes will be performed at every byte offset.
        output_file (str): Path to the file where the address-value pairs will be saved.
        mode (str): Mode for opening the output file, 'w' for write (default) or 'a' for append.
        seed (int): Seed for the random number generator (default is 1).


    """

    byte_width = width // 8
    if aligned:
        increment = byte_width
    else:
        increment = 1

    rng = random.Random(seed)

    if mode != "w" and not os.path.exists(output_file):
        open(output_file, "w").close();

    with open(output_file, mode) as of:
        for offset in range(0, size, increment):
            addr = base_addr + offset
            if width == 8:
                value = rng.randint(0, 0xFF)
            elif width == 16:
                value = rng.randint(0, 0xFFFF)
            elif width == 32:
                value = rng.randint(0, 0xFFFFFFFF)
            else:
                value = rng.randint(0, 0xFFFFFFFFFFFFFFFF)

            addr_str = "0x{:016x}".format(addr)
            value_str = "0x{:016x}".format(value)

            if rw == 'w':
                if width <= 64:
                    devmem_command = f"devmem {addr_str} {width} {value_str}"
                else:
                    value2_str = "0x{:016x}".format(rng.randint(0, 0xFFFFFFFFFFFFFFFF))
                    devmem_command = f"devmem128 {addr_str} {value_str} {value2_str}"
            elif rw == 'r':
                if width <= 64:
                    devmem_command = f"devmem {addr_str} {width}"
                else:
                    devmem_command = f"devmem128 {addr_str}"
            of.write(f"{devmem_command}\n")

        of.close()
        os.chmod(output_file, 0o755)  # rwxr-xr-x permissions

def generate_randomized_command_script(rw, base_addr, size, aligned, output_file, seed=1):
    """
    Generates a sequence of devmem commands with randomized widths and offsets.
    """
    rng = random.Random(seed)
    widths = [8, 16, 32, 64, 128]
    for n in range(size):
        random_width = rng.choice(widths)
        random_offset = rng.randint(0, size - 1)
        if aligned:
            # Ensure the random offset is aligned to the random width
            random_offset = (random_offset // (random_width // 8)) * (random_width // 8)
        if n == 0:
            mode = "w"
        else:
            mode = "a"

        generate_command_script(rw, base_addr + random_offset, random_width // 8, random_width, aligned, output_file, mode)

def main():
    parser = argparse.ArgumentParser(description="Generate devmem read/write script to a memory region using.")
    parser.add_argument("rw", type=str, choices=['r', 'w'], help="Specify 'r' for read commands or 'w' for write commands")
    parser.add_argument("base_addr", type=lambda x: int(x, 0), help="Base address of the memory region (e.g., 0x1000)")
    parser.add_argument("size", type=lambda x: int(x, 0), help="Size of the memory region in bytes (e.g., 0x100)")
    parser.add_argument("width", type=int, choices=[0, 8, 16, 32, 64, 128], help="Width of the memory writes in bits (8, 16, 32, or 64), 0 for all widths randomized")
    parser.add_argument("aligned", type=str, choices=["aligned", "unaligned"], help="If True, writes will be aligned to the specified width; if False, writes will be at every byte offset")
    parser.add_argument("output_file", type=str, help="Path to the file where the devmem commands will be saved")

    args = parser.parse_args()

    if args.width not in [0, 8, 16, 32, 64, 128]:
        raise ValueError("Invalid width. Width must be 0 (randomized), 8, 16, 32, 64 or 128.")

    if args.rw not in ['r', 'w']:
        raise ValueError("Invalid rw value. Use 'r' for read commands or 'w' for write commands.")

    if args.size <= 0:
        raise ValueError("Size must be a positive integer.")

    if args.base_addr < 0:
        raise ValueError("Base address must be a non-negative integer.")

    if args.aligned == "aligned":
        aligned = True
    else:
        aligned = False

    if args.width != 0:
        generate_command_script(args.rw, args.base_addr, args.size, args.width, aligned, args.output_file, mode="w", seed=1)
    else:
        generate_randomized_command_script(args.rw, args.base_addr, args.size, aligned, args.output_file)


if __name__ == "__main__":
    main()

