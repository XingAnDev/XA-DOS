#include "xa.h"
#include "xa_fs.h"

#define XA_FS_NODE_COUNT XA_FS_MAX_NODES
#define XA_FS_NAME_MAX  24u
#define XA_FS_ROOT      0u
#define XA_FS_INVALID_NODE 0xFFFFFFFFu

struct xa_fs_node {
    bool used;
    bool directory;
    uint16_t name_length;
    uint32_t parent;
    uint32_t size;
    char name[XA_FS_NAME_MAX];
    uint8_t data[XA_FS_FILE_MAX];
};

/*
 * XARFS 0.1 is deliberately a RAM filesystem for the first storage milestone.
 * It provides a real directory tree and file operations, but is volatile:
 * contents are lost when the kernel restarts. Persistent storage will be added
 * after XA-DOS has a block-device driver.
 */
static struct xa_fs_node nodes[XA_FS_NODE_COUNT];
static uint32_t current_directory = XA_FS_ROOT;
static bool filesystem_ready;

static void zero_bytes(void *destination, size_t count) {
    uint8_t *bytes = (uint8_t *)destination;
    for (size_t i = 0; i < count; ++i) bytes[i] = 0;
}

static size_t string_length_bounded(const char *text, size_t limit) {
    size_t length = 0u;
    if (text == NULL) return 0u;
    while (length < limit && text[length] != '\0') ++length;
    return length;
}

static char lower_ascii(char c) {
    if (c >= 'A' && c <= 'Z') return (char)(c - 'A' + 'a');
    return c;
}

static bool equal_nocase_n(const char *a, const char *b, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        if (lower_ascii(a[i]) != lower_ascii(b[i])) return false;
    }
    return true;
}

static bool is_separator(char c) {
    return c == '/' || c == '\\';
}

static void append_char(char *buffer, size_t capacity, size_t *length, char c) {
    if (*length + 1u < capacity) {
        buffer[*length] = c;
        ++(*length);
        buffer[*length] = '\0';
    }
}

static void append_text(char *buffer, size_t capacity, size_t *length, const char *text) {
    if (text == NULL) return;
    while (*text != '\0' && *length + 1u < capacity) {
        buffer[*length] = *text++;
        ++(*length);
    }
    if (capacity != 0) buffer[*length] = '\0';
}

static void make_path_for_node(uint32_t node, char *buffer, size_t capacity) {
    if (buffer == NULL || capacity == 0) return;
    buffer[0] = '\0';
    if (node >= XA_FS_NODE_COUNT || !nodes[node].used) return;

    uint32_t ancestry[XA_FS_NODE_COUNT];
    size_t depth = 0;
    while (node != XA_FS_ROOT && depth < XA_FS_NODE_COUNT) {
        ancestry[depth++] = node;
        node = nodes[node].parent;
    }

    size_t length = 0;
    append_text(buffer, capacity, &length, "OS:\\");
    while (depth > 0 && length + 1u < capacity) {
        uint32_t part = ancestry[--depth];
        append_text(buffer, capacity, &length, nodes[part].name);
        if (depth > 0) append_char(buffer, capacity, &length, '\\');
    }
}

static uint32_t find_child(uint32_t parent, const char *name, size_t name_length) {
    for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
        if (!nodes[i].used || nodes[i].parent != parent) continue;
        if (nodes[i].name_length != name_length) continue;
        if (equal_nocase_n(nodes[i].name, name, name_length)) return i;
    }
    return XA_FS_INVALID_NODE;
}

static xa_fs_result_t allocate_node(uint32_t parent, const char *name,
                                    size_t name_length, bool directory,
                                    uint32_t *result) {
    if (name_length == 0 || name_length >= XA_FS_NAME_MAX) return XA_FS_NAME_TOO_LONG;
    if (parent >= XA_FS_NODE_COUNT || !nodes[parent].used || !nodes[parent].directory) {
        return XA_FS_NOT_DIRECTORY;
    }
    if (find_child(parent, name, name_length) != XA_FS_INVALID_NODE) {
        return XA_FS_ALREADY_EXISTS;
    }

    for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
        if (nodes[i].used) continue;
        zero_bytes(&nodes[i], sizeof(nodes[i]));
        nodes[i].used = true;
        nodes[i].directory = directory;
        nodes[i].parent = parent;
        nodes[i].name_length = (uint16_t)name_length;
        for (size_t n = 0; n < name_length; ++n) nodes[i].name[n] = name[n];
        nodes[i].name[name_length] = '\0';
        *result = i;
        return XA_FS_OK;
    }
    return XA_FS_NO_SPACE;
}

static xa_fs_result_t resolve_path(const char *path, uint32_t start,
                                   uint32_t *result) {
    if (path == NULL || result == NULL || start >= XA_FS_NODE_COUNT || !nodes[start].used) {
        return XA_FS_INVALID_PATH;
    }

    size_t path_length = string_length_bounded(path, XA_FS_PATH_MAX);
    if (path_length >= XA_FS_PATH_MAX) return XA_FS_INVALID_PATH;

    const char *cursor = path;
    uint32_t current = start;
    if (is_separator(*cursor)) current = XA_FS_ROOT;

    /* Match the complete supported drive prefix without directly indexing a
     * possibly short path. Other drive-like prefixes fall through to normal
     * component resolution and cannot be created because ':' is forbidden in
     * names by resolve_parent(). */
    if (path_length >= 3u && equal_nocase_n(cursor, "OS:", 3u)) {
        current = XA_FS_ROOT;
        cursor += 3;
    }

    while (*cursor != '\0') {
        while (is_separator(*cursor)) ++cursor;
        if (*cursor == '\0') break;

        const char *component = cursor;
        while (*cursor != '\0' && !is_separator(*cursor)) ++cursor;
        size_t component_length = (size_t)(cursor - component);

        if (component_length == 1u && component[0] == '.') continue;
        if (component_length == 2u && component[0] == '.' && component[1] == '.') {
            if (current != XA_FS_ROOT) current = nodes[current].parent;
            continue;
        }
        if (component_length == 0 || component_length >= XA_FS_NAME_MAX) {
            return XA_FS_NAME_TOO_LONG;
        }
        if (!nodes[current].directory) return XA_FS_NOT_DIRECTORY;

        uint32_t child = find_child(current, component, component_length);
        if (child == XA_FS_INVALID_NODE) return XA_FS_NOT_FOUND;
        current = child;
    }

    *result = current;
    return XA_FS_OK;
}

static xa_fs_result_t resolve_parent(const char *path, uint32_t *parent,
                                     char *name, size_t name_capacity,
                                     size_t *name_length) {
    if (path == NULL || parent == NULL || name == NULL || name_capacity == 0) {
        return XA_FS_INVALID_PATH;
    }

    size_t length = string_length_bounded(path, XA_FS_PATH_MAX);
    if (length == 0 || length >= XA_FS_PATH_MAX) return XA_FS_INVALID_PATH;

    char temporary[XA_FS_PATH_MAX];
    for (size_t i = 0; i <= length; ++i) temporary[i] = path[i];
    while (length > 0 && is_separator(temporary[length - 1u])) {
        temporary[--length] = '\0';
    }
    if (length == 0) return XA_FS_INVALID_PATH;

    size_t leaf_start = length;
    while (leaf_start > 0 && !is_separator(temporary[leaf_start - 1u])) --leaf_start;
    size_t leaf_length = length - leaf_start;
    if (leaf_length == 0 || leaf_length >= name_capacity || leaf_length >= XA_FS_NAME_MAX) {
        return XA_FS_NAME_TOO_LONG;
    }
    if ((leaf_length == 1u && temporary[leaf_start] == '.') ||
        (leaf_length == 2u && temporary[leaf_start] == '.' && temporary[leaf_start + 1u] == '.')) {
        return XA_FS_INVALID_PATH;
    }
    for (size_t i = 0; i < leaf_length; ++i) {
        char c = temporary[leaf_start + i];
        if (c == ':' || c == '\\' || c == '/') return XA_FS_INVALID_PATH;
        name[i] = c;
    }
    name[leaf_length] = '\0';
    if (name_length != NULL) *name_length = leaf_length;

    if (leaf_start == 0) {
        *parent = current_directory;
    } else {
        temporary[leaf_start - 1u] = '\0';
        if (leaf_start == 1u && is_separator(path[0])) {
            temporary[1] = '\0';
            temporary[0] = path[0];
        }
        xa_fs_result_t status = resolve_path(temporary, current_directory, parent);
        if (status != XA_FS_OK) return status;
    }

    if (!nodes[*parent].directory) return XA_FS_NOT_DIRECTORY;
    return XA_FS_OK;
}

static xa_fs_result_t resolve_file_or_create(const char *path, bool create,
                                             uint32_t *file_node) {
    uint32_t node = XA_FS_INVALID_NODE;
    xa_fs_result_t status = resolve_path(path, current_directory, &node);
    if (status == XA_FS_OK) {
        if (nodes[node].directory) return XA_FS_IS_DIRECTORY;
        *file_node = node;
        return XA_FS_OK;
    }
    if (status != XA_FS_NOT_FOUND || !create) return status;

    uint32_t parent = XA_FS_INVALID_NODE;
    char name[XA_FS_NAME_MAX];
    size_t name_length = 0;
    status = resolve_parent(path, &parent, name, sizeof(name), &name_length);
    if (status != XA_FS_OK) return status;
    return allocate_node(parent, name, name_length, false, file_node);
}

void xa_fs_init(void) {
    zero_bytes(nodes, sizeof(nodes));
    nodes[XA_FS_ROOT].used = true;
    nodes[XA_FS_ROOT].directory = true;
    nodes[XA_FS_ROOT].parent = XA_FS_ROOT;
    nodes[XA_FS_ROOT].name[0] = '\0';
    nodes[XA_FS_ROOT].name_length = 0;
    current_directory = XA_FS_ROOT;
    filesystem_ready = true;

    uint32_t readme = XA_FS_INVALID_NODE;
    const char welcome[] =
        "Welcome to XA-DOS " XA_VERSION ".\n"
        "This is the XARFS volatile RAM filesystem.\n"
        "Files are lost when the system reboots.\n"
        "Persistent disks will arrive with a block driver.\n";
    if (allocate_node(XA_FS_ROOT, "README.TXT", 10u, false, &readme) == XA_FS_OK) {
        size_t length = sizeof(welcome) - 1u;
        if (length > XA_FS_FILE_MAX) length = XA_FS_FILE_MAX;
        for (size_t i = 0; i < length; ++i) nodes[readme].data[i] = (uint8_t)welcome[i];
        nodes[readme].size = (uint32_t)length;
    }

    uint32_t system_dir = XA_FS_INVALID_NODE;
    if (allocate_node(XA_FS_ROOT, "SYSTEM", 6u, true, &system_dir) == XA_FS_OK) {
        uint32_t version_file = XA_FS_INVALID_NODE;
        if (allocate_node(system_dir, "VERSION.TXT", 11u, false, &version_file) == XA_FS_OK) {
            const char version[] = "XA-DOS " XA_VERSION "\nXARFS 0.1 (RAM)\nXAE-VM 2.0 (XAE1 COMPATIBLE)\n";
            size_t length = sizeof(version) - 1u;
            for (size_t i = 0; i < length; ++i) nodes[version_file].data[i] = (uint8_t)version[i];
            nodes[version_file].size = (uint32_t)length;
        }
    }
}

void xa_fs_getcwd(char *buffer, size_t capacity) {
    if (buffer == NULL || capacity == 0) return;
    if (!filesystem_ready) {
        size_t length = 0;
        buffer[0] = '\0';
        append_text(buffer, capacity, &length, "OS:\\");
        return;
    }
    make_path_for_node(current_directory, buffer, capacity);
}

void xa_fs_print_cwd(void) {
    char path[XA_FS_PATH_MAX];
    xa_fs_getcwd(path, sizeof(path));
    terminal_write(path);
    terminal_newline();
}

xa_fs_result_t xa_fs_chdir(const char *path) {
    uint32_t node = XA_FS_INVALID_NODE;
    xa_fs_result_t status = resolve_path(path, current_directory, &node);
    if (status != XA_FS_OK) return status;
    if (!nodes[node].directory) return XA_FS_NOT_DIRECTORY;
    current_directory = node;
    return XA_FS_OK;
}

void xa_fs_list(const char *path) {
    uint32_t target = current_directory;
    if (path != NULL && *path != '\0') {
        xa_fs_result_t status = resolve_path(path, current_directory, &target);
        if (status != XA_FS_OK) {
            terminal_write("DIRECTORY NOT FOUND\n");
            return;
        }
    }

    if (!nodes[target].directory) {
        terminal_write(nodes[target].name);
        terminal_write("  ");
        terminal_write_u64(nodes[target].size);
        terminal_write(" BYTES\n");
        return;
    }

    char path_buffer[XA_FS_PATH_MAX];
    make_path_for_node(target, path_buffer, sizeof(path_buffer));
    terminal_write("DIRECTORY OF ");
    terminal_write(path_buffer);
    terminal_write("\n\n");

    uint32_t files = 0;
    uint32_t directories = 0;
    uint64_t bytes = 0;
    for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
        if (!nodes[i].used || nodes[i].parent != target) continue;
        if (nodes[i].directory) {
            terminal_write("<DIR>       ");
            ++directories;
        } else {
            terminal_write("<FILE>      ");
            terminal_write_u64(nodes[i].size);
            terminal_write(" B  ");
            ++files;
            bytes += nodes[i].size;
        }
        terminal_write(nodes[i].name);
        terminal_newline();
    }
    terminal_newline();
    terminal_write_u64(files);
    terminal_write(" FILE(S), ");
    terminal_write_u64(bytes);
    terminal_write(" BYTES\n");
    terminal_write_u64(directories);
    terminal_write(" DIR(S)\n");
}

static void tree_walk(uint32_t directory, uint32_t depth) {
    for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
        if (!nodes[i].used || nodes[i].parent != directory) continue;
        for (uint32_t indent = 0; indent < depth; ++indent) terminal_write("  ");
        terminal_write("|-- ");
        terminal_write(nodes[i].name);
        if (nodes[i].directory) terminal_write("\\");
        terminal_newline();
        if (nodes[i].directory && depth + 1u < XA_FS_NODE_COUNT) {
            tree_walk(i, depth + 1u);
        }
    }
}

size_t xa_fs_list_files(xa_fs_dirent_t *entries, size_t capacity) {
    if (capacity != 0u && entries == NULL) return 0u;
    size_t total = 0u;
    for (uint32_t i = 1u; i < XA_FS_NODE_COUNT; ++i) {
        if (!nodes[i].used || nodes[i].directory) continue;
        if (total < capacity) {
            make_path_for_node(i, entries[total].path, sizeof(entries[total].path));
            entries[total].size_bytes = nodes[i].size;
        }
        ++total;
    }
    return total;
}

void xa_fs_tree(const char *path) {
    uint32_t root = current_directory;
    if (path != NULL && *path != '\0') {
        xa_fs_result_t status = resolve_path(path, current_directory, &root);
        if (status != XA_FS_OK) {
            terminal_write("PATH NOT FOUND\n");
            return;
        }
    }
    if (!nodes[root].directory) {
        terminal_write(nodes[root].name);
        terminal_newline();
        return;
    }

    char root_path[XA_FS_PATH_MAX];
    make_path_for_node(root, root_path, sizeof(root_path));
    terminal_write(root_path);
    terminal_newline();
    tree_walk(root, 0);
}

void xa_fs_df(void) {
    uint32_t used_nodes = 0;
    uint64_t used_bytes = 0;
    for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
        if (!nodes[i].used) continue;
        ++used_nodes;
        if (!nodes[i].directory) used_bytes += nodes[i].size;
    }
    terminal_write("XARFS RAM FILESYSTEM\n");
    terminal_write("--------------------\n");
    terminal_write("NODES USED:       ");
    terminal_write_u64(used_nodes);
    terminal_write(" / ");
    terminal_write_u64(XA_FS_NODE_COUNT - 1u);
    terminal_newline();
    terminal_write("FILE DATA USED:   ");
    terminal_write_u64(used_bytes);
    terminal_write(" / ");
    terminal_write_u64((uint64_t)(XA_FS_NODE_COUNT - 1u) * XA_FS_FILE_MAX);
    terminal_write(" BYTES\n");
    terminal_write("STORAGE: VOLATILE RAM\n");
    terminal_write("PERSISTENCE: NONE (DATA LOST ON REBOOT)\n");
}

xa_fs_result_t xa_fs_mkdir(const char *path) {
    uint32_t parent = XA_FS_INVALID_NODE;
    char name[XA_FS_NAME_MAX];
    size_t length = 0;
    xa_fs_result_t status = resolve_parent(path, &parent, name, sizeof(name), &length);
    if (status != XA_FS_OK) return status;
    uint32_t node = XA_FS_INVALID_NODE;
    return allocate_node(parent, name, length, true, &node);
}

xa_fs_result_t xa_fs_touch(const char *path) {
    uint32_t file = XA_FS_INVALID_NODE;
    return resolve_file_or_create(path, true, &file);
}

xa_fs_result_t xa_fs_write(const char *path, const char *data, bool append) {
    if (data == NULL) data = "";
    size_t data_length = string_length_bounded(data, XA_FS_FILE_MAX + 1u);
    if (data_length > XA_FS_FILE_MAX) return XA_FS_FILE_TOO_LARGE;
    uint32_t file = XA_FS_INVALID_NODE;
    xa_fs_result_t status = resolve_file_or_create(path, true, &file);
    if (status != XA_FS_OK) return status;

    uint32_t offset = append ? nodes[file].size : 0u;
    bool add_newline = append && offset > 0u && nodes[file].data[offset - 1u] != '\n';
    size_t extra = add_newline ? 1u : 0u;
    if (data_length + extra > XA_FS_FILE_MAX - offset) return XA_FS_FILE_TOO_LARGE;
    if (!append) nodes[file].size = 0;
    if (add_newline) nodes[file].data[offset++] = (uint8_t)'\n';
    for (size_t i = 0; i < data_length; ++i) {
        nodes[file].data[offset + i] = (uint8_t)data[i];
    }
    nodes[file].size = offset + (uint32_t)data_length;
    return XA_FS_OK;
}

xa_fs_result_t xa_fs_cat(const char *path) {
    uint32_t file = XA_FS_INVALID_NODE;
    xa_fs_result_t status = resolve_path(path, current_directory, &file);
    if (status != XA_FS_OK) return status;
    if (nodes[file].directory) return XA_FS_IS_DIRECTORY;
    for (uint32_t i = 0; i < nodes[file].size; ++i) {
        terminal_putc((char)nodes[file].data[i]);
    }
    if (nodes[file].size == 0 || nodes[file].data[nodes[file].size - 1u] != '\n') {
        terminal_newline();
    }
    return XA_FS_OK;
}

xa_fs_result_t xa_fs_remove(const char *path, bool directory) {
    uint32_t node = XA_FS_INVALID_NODE;
    xa_fs_result_t status = resolve_path(path, current_directory, &node);
    if (status != XA_FS_OK) return status;
    if (node == XA_FS_ROOT) return XA_FS_INVALID_PATH;
    if (directory != nodes[node].directory) {
        return directory ? XA_FS_NOT_DIRECTORY : XA_FS_IS_DIRECTORY;
    }
    if (nodes[node].directory) {
        for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
            if (nodes[i].used && nodes[i].parent == node) return XA_FS_DIRECTORY_NOT_EMPTY;
        }
    }
    if (current_directory == node) current_directory = nodes[node].parent;
    zero_bytes(&nodes[node], sizeof(nodes[node]));
    return XA_FS_OK;
}


static bool chars_equal_nocase(char a, char b) {
    return lower_ascii(a) == lower_ascii(b);
}

static bool starts_with_nocase(const char *text, const char *prefix, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        if (text[i] == '\0' || lower_ascii(text[i]) != lower_ascii(prefix[i])) return false;
    }
    return true;
}

size_t xa_fs_complete(const char *partial, char *replacement, size_t capacity,
                      bool *unique, bool *is_directory) {
    if (partial == NULL || replacement == NULL || capacity == 0) return 0;
    replacement[0] = '\0';
    if (unique != NULL) *unique = false;
    if (is_directory != NULL) *is_directory = false;

    size_t length = string_length_bounded(partial, XA_FS_PATH_MAX);
    if (length >= XA_FS_PATH_MAX) return 0;

    size_t separator = length;
    while (separator > 0 && !is_separator(partial[separator - 1u])) --separator;
    size_t leaf_start = separator;
    size_t leaf_length = length - leaf_start;

    uint32_t parent = current_directory;
    if (separator > 0) {
        char parent_path[XA_FS_PATH_MAX];
        size_t parent_length = separator - 1u;
        if (parent_length == 0) {
            parent_path[0] = '/';
            parent_path[1] = '\0';
        } else {
            for (size_t i = 0; i < parent_length; ++i) parent_path[i] = partial[i];
            parent_path[parent_length] = '\0';
        }
        if (resolve_path(parent_path, current_directory, &parent) != XA_FS_OK ||
            !nodes[parent].directory) return 0;
    }

    if (leaf_length >= XA_FS_NAME_MAX) return 0;
    uint32_t first_match = XA_FS_INVALID_NODE;
    size_t match_count = 0;
    size_t common_length = 0;
    for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
        if (!nodes[i].used || nodes[i].parent != parent) continue;
        if (!starts_with_nocase(nodes[i].name, partial + leaf_start, leaf_length)) continue;
        if (first_match == XA_FS_INVALID_NODE) {
            first_match = i;
            common_length = nodes[i].name_length;
        } else {
            size_t limit = common_length < nodes[i].name_length ? common_length : nodes[i].name_length;
            size_t j = 0;
            while (j < limit && chars_equal_nocase(nodes[first_match].name[j], nodes[i].name[j])) ++j;
            common_length = j;
        }
        ++match_count;
    }
    if (match_count == 0 || first_match == XA_FS_INVALID_NODE) return 0;

    size_t out_length = 0;
    for (size_t i = 0; i < separator; ++i) {
        if (out_length + 1u >= capacity) return 0;
        replacement[out_length++] = partial[i];
    }
    for (size_t i = 0; i < common_length; ++i) {
        if (out_length + 1u >= capacity) return 0;
        replacement[out_length++] = nodes[first_match].name[i];
    }
    replacement[out_length] = '\0';
    if (unique != NULL) *unique = match_count == 1u;
    if (is_directory != NULL && match_count == 1u) *is_directory = nodes[first_match].directory;
    return match_count;
}

xa_fs_result_t xa_fs_write_bytes(const char *path, const void *data, size_t size) {
    if ((data == NULL && size != 0) || size > XA_FS_FILE_MAX) return XA_FS_FILE_TOO_LARGE;
    uint32_t file = XA_FS_INVALID_NODE;
    xa_fs_result_t status = resolve_file_or_create(path, true, &file);
    if (status != XA_FS_OK) return status;
    const uint8_t *source = (const uint8_t *)data;
    for (size_t i = 0; i < size; ++i) nodes[file].data[i] = source[i];
    for (size_t i = size; i < nodes[file].size; ++i) nodes[file].data[i] = 0;
    nodes[file].size = (uint32_t)size;
    return XA_FS_OK;
}

xa_fs_result_t xa_fs_read_bytes(const char *path, void *buffer, size_t capacity, size_t *size_out) {
    if (path == NULL || buffer == NULL) return XA_FS_INVALID_PATH;
    uint32_t file = XA_FS_INVALID_NODE;
    xa_fs_result_t status = resolve_path(path, current_directory, &file);
    if (status != XA_FS_OK) return status;
    if (nodes[file].directory) return XA_FS_IS_DIRECTORY;
    if (size_out != NULL) *size_out = nodes[file].size;
    if (capacity < nodes[file].size) return XA_FS_FILE_TOO_LARGE;
    uint8_t *destination = (uint8_t *)buffer;
    for (uint32_t i = 0; i < nodes[file].size; ++i) destination[i] = nodes[file].data[i];
    return XA_FS_OK;
}


void xa_fs_print_completions(const char *partial) {
    if (partial == NULL) partial = "";
    size_t length = string_length_bounded(partial, XA_FS_PATH_MAX);
    if (length >= XA_FS_PATH_MAX) return;
    size_t separator = length;
    while (separator > 0 && !is_separator(partial[separator - 1u])) --separator;
    size_t leaf_start = separator;
    size_t leaf_length = length - leaf_start;
    uint32_t parent = current_directory;
    if (separator > 0) {
        char parent_path[XA_FS_PATH_MAX];
        size_t parent_length = separator - 1u;
        if (parent_length == 0) {
            parent_path[0] = '/'; parent_path[1] = '\0';
        } else {
            for (size_t i = 0; i < parent_length; ++i) parent_path[i] = partial[i];
            parent_path[parent_length] = '\0';
        }
        if (resolve_path(parent_path, current_directory, &parent) != XA_FS_OK ||
            !nodes[parent].directory) return;
    }
    terminal_write("COMPLETIONS:\n");
    for (uint32_t i = 1; i < XA_FS_NODE_COUNT; ++i) {
        if (!nodes[i].used || nodes[i].parent != parent) continue;
        if (!starts_with_nocase(nodes[i].name, partial + leaf_start, leaf_length)) continue;
        if (nodes[i].directory) terminal_write("<DIR>  ");
        else terminal_write("       ");
        terminal_write(nodes[i].name);
        terminal_newline();
    }
}
