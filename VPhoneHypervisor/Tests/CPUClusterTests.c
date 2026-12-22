#include "../vphone_hv.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Serialized Apple DeviceTree fixture with a root, /cpus and up to eight
// CPU nodes. Compare the entire serialized tree, including property widths.
struct named_node {
    uint32_t props, children;
    char key[32];
    uint32_t len;
    char name[8];
};
struct property {
    char key[32];
    uint32_t len, value;
};
enum {
    TREE_SIZE = 8 + sizeof(struct named_node) +
        VPHONE_MAX_AP_CPUS * (sizeof(struct named_node) + 3 * sizeof(struct property))
};

static size_t fixture(uint8_t *out, unsigned n, bool cluster, uint32_t last_reg) {
    uint8_t *p = out;
    const uint32_t root[] = {0, 1};
    memcpy(p, root, sizeof(root));
    p += sizeof(root);
    struct named_node cpus = {1, n, "name", 5, "cpus"};
    memcpy(p, &cpus, sizeof(cpus));
    p += sizeof(cpus);
    for (unsigned i = 0; i < n; i++) {
        struct named_node cpu = {cluster ? 4U : 2U, 0, "name", 5, "cpu0"};
        cpu.name[3] += i;
        memcpy(p, &cpu, sizeof(cpu));
        p += sizeof(cpu);
        const struct property props[] = {
            {"reg", 4, i == n - 1 ? last_reg : i},
            {"cluster-type", 2, 'E'}, {"cluster-id", 4, 0}
        };
        size_t len = cluster ? sizeof(props) : sizeof(props[0]);
        memcpy(p, props, len);
        p += len;
    }
    return p - out;
}

static void check_tree(vphone_dt_node_t *tree, unsigned n, bool cluster, uint32_t last_reg) {
    uint8_t got[TREE_SIZE], want[TREE_SIZE];
    size_t len = fixture(want, n, cluster, last_reg);
    assert(vphone_dt_serialize(tree, NULL) == len && len <= sizeof(got));
    assert(vphone_dt_serialize(tree, got) == len && !memcmp(got, want, len));
}

int main(void) {
    uint8_t input[TREE_SIZE];
    const unsigned max = VPHONE_MAX_AP_CPUS;
    size_t len = fixture(input, max, false, max - 1);
    for (unsigned n = 1; n <= max; n++) {
        vphone_dt_node_t *tree = vphone_dt_parse(input, len);
        assert(tree);
        vphone_dt_trim_cpus(tree, n);
        check_tree(tree, n, false, n - 1);
        assert(!vphone_dt_set_e_cluster(tree, 0) && !vphone_dt_set_e_cluster(tree, n + 1));
        assert(vphone_dt_set_e_cluster(tree, n));
        check_tree(tree, n, true, n - 1);
        assert(!vphone_dt_set_e_cluster(tree, n)); // already described
        vphone_dt_free(tree);
    }
    len = fixture(input, 2, false, 0x100);
    vphone_dt_node_t *tree = vphone_dt_parse(input, len);
    assert(tree && !vphone_dt_set_e_cluster(tree, 2));
    check_tree(tree, 2, false, 0x100);
    vphone_dt_node_t *cpu = vphone_dt_find(tree, "cpu1");
    vphone_dt_remove_prop(cpu, "reg");
    assert(!vphone_dt_set_e_cluster(tree, 2));
    vphone_dt_remove_child(tree, "cpus");
    assert(!vphone_dt_set_e_cluster(tree, 2));
    vphone_dt_free(tree);
    puts("Single E cluster serialization and incompatible topology tests passed");
}
