/**
 * @file QTests for the tss-bridge device
 *
 * @author Oskari Heiononen, Nokia 2025
 */

#include <stdio.h>
#include <semaphore.h>
#include <unistd.h>
#include <stdint.h>
#include <sys/time.h>

#include "qemu/osdep.h"
#include "libqtest.h"
#include "libqos/libqos.h"
#include "tss.h"


/*
  snippet from MEMORY MAP for arm -machine virt:
    [VIRT_MMIO] =               { 0x0a000000, 0x00000200 },
    [VIRT_PLATFORM_BUS] =       { 0x0c000000, 0x02000000 },
    [VIRT_SECURE_MEM] =         { 0x0e000000, 0x01000000 },
    [VIRT_PCIE_MMIO] =          { 0x10000000, 0x2eff0000 },
    [VIRT_PCIE_PIO] =           { 0x3eff0000, 0x00010000 },
    [VIRT_PCIE_ECAM] =          { 0x3f000000, 0x01000000 },
*/

#define TSS_BRIDGE_IO_ADDR 0x10000000
#define TSS_BRIDGE_IO_SIZE 0x1000
#define TSS_BRIDGE_MAPADDR 0x3eff0000
#define TSS_BRIDGE_MAPADDR_IO_ADDR 0x10002000

// QEMU startup arguments
#define QEMU_EXTRA_ARGS "-machine virt -device tss-bridge,io-addr=0x10000000,io-size=0x1000,name=\"tss_bridge_normal\",debug=1"
#define QEMU_EXTRA_ARGS_ADDR_SPACE "-machine virt -device tss-bridge,io-addr=0x10000000,io-size=0x1000,io-addr-space=2,name=\"tss_bridge_addr_space_2\",debug=1"
#define QEMU_EXTRA_ARGS_MAPADDR "-machine virt -device tss-bridge,io-addr=0x10002000,io-size=0x1000,map-addr=0x3eff0000,name=\"tss_bridge_mapaddr\",debug=1"

// Parameters for TssEndpoint created in the model thread
typedef struct ModelArgs {
    uint64_t addressSpace;
    uint64_t baseAddress;
    uint64_t sizeBytes;
    uint32_t flags;
    const char* name[32];
    // pointer to a variable which holds the read value that the model should write to the transaction
    // NULL if not a read transaction
    uint64_t* read_value_ptr;
} ModelArgs;

// Shared transaction pointer used by the main and the model thread
TssTransaction* transaction;

// Semaphore for synchronizing access to the transaction
sem_t transaction_sem;

// Starts a model tread which acts as the TSS endpoint for receiving write/read transactions
static void* start_test_model(void* arg);

// Test writing width_bytes wide values to tss-bridge
static void test_writes_with_width(QTestState* state, int width_bytes);

// Test reading width_bytes wide random values, model_read_value_ptr is used to
// assert that value written to the transaction by the model is equal to the value QEMU reads
static void test_reads_with_width(QTestState* state, int width_bytes,
                                  uint64_t* model_read_value_ptr);

// Tests aligned writing of 8, 16, 32, and 64 bit values to tss-bridge mmio region
static void test_write(void);

// Test aligned reads of 8, 16, 32, and 64 bit values from tss-bridge
static void test_read(void);

// Tests that tss-bridge reading and writing works in address space 2
static void test_address_space(void);

// Tests that reading and writing works when mapaddr property is used to have a different
// address for tss-bridge in the QEMU memory map than in tss
static void test_mapadrr(void);

// Helper for hard resetting QEMU guest
static void reset_qemu(QTestState* state);

// Make sure that tss-server is running before executing the test
int main(int argc, char **argv)
{
    int result;
    g_test_init(&argc, &argv, NULL);

    // init semaphore for transactions
    sem_init(&transaction_sem, 0, 0);

    // add test functions to the test
    qtest_add_func("/tss/tss-bridge/write", test_write);
    qtest_add_func("/tss/tss-bridge/read", test_read);
    qtest_add_func("/tss/tss-bridge/address-space", test_address_space);
    qtest_add_func("/tss/tss-bridge/mapaddr", test_mapadrr);

    // start test
    result = g_test_run();

    sem_destroy(&transaction_sem);

    return result;
}

// Performs system_reset on QEMU quest
static void reset_qemu(QTestState* state)
{
    qtest_qmp_assert_success(state, "{'execute': 'system_reset' }");
}


// Called when thread is canceled, cleans up endpoint from server
static void model_cleanup(void* arg)
{
    TssEndpoint* endpoint = (TssEndpoint*)arg;
    TssDestroyObject(endpoint);
}

static void* start_test_model(void* arg)
{
    ModelArgs* model_args = (ModelArgs*)arg;

    if (TssConnect(*model_args->name) != S_OK) {
        exit(1);
    }
    TssEndpoint* endpoint = TssCreateEndpoint(
        model_args->addressSpace, model_args->baseAddress,
        model_args->sizeBytes, model_args->flags
    );
    TssJoinSimulation();

    // Register thread cleanup handler to remove endoint from server when thread is canceled
    pthread_cleanup_push(model_cleanup, endpoint);

    while(true) {
        transaction = TssWaitAndGetTransaction(endpoint);
        if (transaction == NULL) {
            // Null transaction is sent when QEMU is shutting down, AND sometimes in test_num_tranascrions
            continue;
        }

        // If read transaction
        if ((model_args->read_value_ptr != NULL) && (model_args->flags & TSS_READABLE)) {
            transaction->value[0] = *(model_args->read_value_ptr);
        }

        TssTargetEndTransaction(transaction);

        // Allow test to check the transaction
        sem_post(&transaction_sem);
    }
    pthread_cleanup_pop(1);
    return NULL;
}

static void test_writes_with_width(QTestState* state, int width_bytes)
{
    for (unsigned written_values = 0; written_values < TSS_BRIDGE_IO_SIZE / width_bytes; written_values++) {
        uint64_t write_address = TSS_BRIDGE_IO_ADDR + (written_values * width_bytes);

        // Generate random value of appropriate width
        uint64_t write_value = ((rand() << 31) | rand()) & ((1ULL << (width_bytes * 8)) - 1);

        // Write test data
        switch (width_bytes) {
            case 1:
                qtest_writeb(state, write_address, (uint8_t)write_value);
                break;
            case 2:
                qtest_writew(state, write_address, (uint16_t)write_value);
                break;
            case 4:
                qtest_writel(state, write_address, (uint32_t)write_value);
                break;
            case 8:
                qtest_writeq(state, write_address, (uint64_t)write_value);
                break;
            default:
                g_assert_not_reached();
                break;
        }

        // Wait for transaction to be finished
        sem_wait(&transaction_sem);

        // Check results
        g_assert(TssIsWriteTransaction(transaction));
        g_assert(transaction->lengthBytes == width_bytes);
        g_assert(transaction->value[0] == write_value);
        g_assert(transaction->addressSpace == 0);
        g_assert((transaction->baseAddress + transaction->offset) == write_address);
    }
}

static void test_write(void)
{
    ModelArgs model_args = { TSS_ARM_ADDRESS_SPACE, TSS_BRIDGE_IO_ADDR, TSS_BRIDGE_IO_SIZE,
                             TSS_WRITABLE | TSS_NOTIFICATIONS, {"write-test"},
                             NULL };

    // create and start write test model thread
    pthread_t model_thread;
    pthread_create(&model_thread, NULL, start_test_model, &model_args);

    QTestState* state = qtest_init(QEMU_EXTRA_ARGS);

    test_writes_with_width(state, 1);

    reset_qemu(state);
    test_writes_with_width(state, 2);

    reset_qemu(state);
    test_writes_with_width(state, 4);

    reset_qemu(state);
    test_writes_with_width(state, 8);

    pthread_cancel(model_thread);
    pthread_join(model_thread, NULL);
}

static void test_reads_with_width(QTestState* state, int width_bytes, uint64_t* model_read_value_ptr)
{
    // mask to be anded with to get proper width for value
    uint64_t mask = (1ULL << (width_bytes * 8)) - 1;

    for (unsigned read_values = 0; read_values < TSS_BRIDGE_IO_SIZE / width_bytes; read_values++) {
        uint64_t read_address = TSS_BRIDGE_IO_ADDR + (read_values * width_bytes);
        *model_read_value_ptr = ((rand() << 31) | rand()) & mask;
        uint64_t read_value = 0;

        switch (width_bytes) {
            case 1:
                read_value = qtest_readb(state, read_address);
                break;
            case 2:
                read_value = qtest_readw(state, read_address);
                break;
            case 4:
                read_value = qtest_readl(state, read_address);
                break;
            case 8:
                read_value = qtest_readq(state, read_address);
                break;
            default:
                g_assert_not_reached();
                break;
        }

        sem_wait(&transaction_sem);

        // Check results
        g_assert(TssIsReadTransaction(transaction));
        g_assert(transaction->lengthBytes == width_bytes);
        g_assert(read_value == *model_read_value_ptr);
        g_assert(transaction->addressSpace == TSS_ARM_ADDRESS_SPACE);
        g_assert((transaction->baseAddress + transaction->offset) == read_address);
    }
}

static void test_read(void)
{
    // This variable is passed to the model and the read test function to check that the read result is correct
    uint64_t model_read_value = 0;

    ModelArgs model_args = { TSS_ARM_ADDRESS_SPACE, TSS_BRIDGE_IO_ADDR, TSS_BRIDGE_IO_SIZE,
                             TSS_READABLE | TSS_NOTIFICATIONS, {"read-test"},
                             &model_read_value };

    pthread_t model_thread;
    pthread_create(&model_thread, NULL, start_test_model, &model_args);

    QTestState* state = qtest_init(QEMU_EXTRA_ARGS);

    test_reads_with_width(state, 1, &model_read_value);

    reset_qemu(state);
    test_reads_with_width(state, 2, &model_read_value);

    reset_qemu(state);
    test_reads_with_width(state, 4, &model_read_value);

    reset_qemu(state);
    test_reads_with_width(state, 8, &model_read_value);

    pthread_cancel(model_thread);
    pthread_join(model_thread, NULL);
}

static void test_address_space(void)
{
    // Test a different address space than ARM
    const unsigned new_addr_space = 2;
    uint64_t magic_value = 0xdeadf00daaaaaaaa;
    const uint64_t address = TSS_BRIDGE_IO_ADDR;
    // uint64_t model_read_value = 0;

    ModelArgs model_args = { new_addr_space, TSS_BRIDGE_IO_ADDR, TSS_BRIDGE_IO_SIZE,
                             TSS_WRITABLE | TSS_NOTIFICATIONS, {"addr-space-test"}, NULL };

    // create and start write test model thread
    pthread_t model_thread;
    pthread_create(&model_thread, NULL, start_test_model, &model_args);
    QTestState* state = qtest_init(QEMU_EXTRA_ARGS_ADDR_SPACE);

    qtest_writeq(state, TSS_BRIDGE_IO_ADDR, magic_value);
    sem_wait(&transaction_sem);

    g_assert(TssIsWriteTransaction(transaction));
    g_assert(transaction->lengthBytes == sizeof(uint64_t));
    g_assert(transaction->value[0] == magic_value);
    g_assert(transaction->addressSpace == new_addr_space);
    g_assert((transaction->baseAddress + transaction->offset) == address);

    pthread_cancel(model_thread);
    pthread_join(model_thread, NULL);

    model_args.flags = TSS_READABLE | TSS_NOTIFICATIONS;
    model_args.read_value_ptr = &magic_value;
    pthread_create(&model_thread, NULL, start_test_model, &model_args);

    reset_qemu(state);

    uint64_t read_value = qtest_readq(state, address);
    sem_wait(&transaction_sem);

    g_assert(TssIsReadTransaction(transaction));
    g_assert(transaction->lengthBytes == sizeof(uint64_t));
    g_assert(read_value == magic_value);
    g_assert(transaction->addressSpace == new_addr_space);
    g_assert((transaction->baseAddress + transaction->offset) == address);


    pthread_cancel(model_thread);
    pthread_join(model_thread, NULL);
}

static void test_mapadrr(void)
{
    uint64_t magic_value = 0xdeadf00daaaaaaaa;
    const uint64_t qemu_address = TSS_BRIDGE_MAPADDR;
    const uint64_t tss_address = TSS_BRIDGE_MAPADDR_IO_ADDR;

    ModelArgs model_args = { TSS_ARM_ADDRESS_SPACE, tss_address, TSS_BRIDGE_IO_SIZE,
                             TSS_WRITABLE | TSS_NOTIFICATIONS, {"mapaddr-test"}, NULL };

    // create and start write test model thread
    pthread_t model_thread;
    pthread_create(&model_thread, NULL, start_test_model, &model_args);
    QTestState* state = qtest_init(QEMU_EXTRA_ARGS_MAPADDR);

    qtest_writeq(state, qemu_address, magic_value);
    sem_wait(&transaction_sem);

    g_assert(TssIsWriteTransaction(transaction));
    g_assert(transaction->lengthBytes == sizeof(uint64_t));
    g_assert(transaction->value[0] == magic_value);
    g_assert(transaction->addressSpace == TSS_ARM_ADDRESS_SPACE);
    g_assert((transaction->baseAddress + transaction->offset) == tss_address);

    pthread_cancel(model_thread);
    pthread_join(model_thread, NULL);

    model_args.flags = TSS_READABLE | TSS_NOTIFICATIONS;
    model_args.read_value_ptr = &magic_value;
    pthread_create(&model_thread, NULL, start_test_model, &model_args);

    reset_qemu(state);

    uint64_t read_value = qtest_readq(state, qemu_address);
    sem_wait(&transaction_sem);

    g_assert(TssIsReadTransaction(transaction));
    g_assert(transaction->lengthBytes == sizeof(uint64_t));
    g_assert(read_value == magic_value);
    g_assert(transaction->addressSpace == TSS_ARM_ADDRESS_SPACE);
    g_assert((transaction->baseAddress + transaction->offset) == tss_address);

    pthread_cancel(model_thread);
    pthread_join(model_thread, NULL);
}
