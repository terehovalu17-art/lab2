#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define CODE_SIZE 256


struct node_t {
    unsigned char symbol;
    unsigned long long frequency;
    struct node_t *next;
    struct node_t *left;
    struct node_t *right;
};


typedef struct {
    char bits[CODE_SIZE];
    int len;
} CodeEntry;


void insert_node(struct node_t **head, struct node_t *node);
struct node_t * list_from_freq_array(unsigned long long *frequencies);
struct node_t * make_new_node(struct node_t *left, struct node_t *right);
struct node_t * make_tree(struct node_t *root);
void make_code_table(struct node_t *root, CodeEntry table[256]);
const char * get_char_code(unsigned char symbol, CodeEntry table[256]);


void insert_node(struct node_t **head, struct node_t *node) {
    if (!head || !node) return;
    if (*head == NULL || node->frequency < (*head)->frequency) {
        node->next = *head;
        *head = node;
        return;
    }
    struct node_t *cur = *head;
    while (cur->next && cur->next->frequency <= node->frequency) {
        cur = cur->next;
    }
    node->next = cur->next;
    cur->next = node;
}


struct node_t * list_from_freq_array(unsigned long long *frequencies) {
    struct node_t *head = NULL;
    for (int i = 0; i < 256; ++i) {
        if (frequencies[i] > 0) {
            struct node_t *n = (struct node_t*)malloc(sizeof(struct node_t));
            if (!n) { perror("malloc"); exit(1); }
            n->symbol = (unsigned char)i;
            n->frequency = frequencies[i];
            n->left = n->right = NULL;
            n->next = NULL;
            insert_node(&head, n);
        }
    }
    return head;
}


struct node_t * make_new_node(struct node_t *left, struct node_t *right) {
    struct node_t *p = (struct node_t*)malloc(sizeof(struct node_t));
    if (!p) { perror("malloc"); exit(1); }
    p->symbol = 0;
    p->frequency = left->frequency + right->frequency;
    p->left = left;
    p->right = right;
    p->next = NULL;
    return p;
}


struct node_t * make_tree(struct node_t *root) {
    if (!root) return NULL;
    if (root->next == NULL) return root; 

    while (root && root->next) {
        struct node_t *a = root;
        struct node_t *b = root->next;
        root = b->next; 

        struct node_t *p = make_new_node(a, b);
        p->next = NULL;
        insert_node(&root, p);
    }
    return root;
}

static void make_code_table_rec(struct node_t *node, CodeEntry table[256], char *buf, int depth) {
    if (!node) return;
    if (!node->left && !node->right) {
        buf[depth] = '\0';
        strncpy(table[node->symbol].bits, buf, CODE_SIZE - 1);
        table[node->symbol].bits[CODE_SIZE-1] = '\0';
        table[node->symbol].len = depth;
        return;
    }
    buf[depth] = '0';
    make_code_table_rec(node->left, table, buf, depth + 1);
    buf[depth] = '1';
    make_code_table_rec(node->right, table, buf, depth + 1);
}

void make_code_table(struct node_t *root, CodeEntry table[256]) {
    for (int i = 0; i < 256; ++i) { table[i].bits[0] = '\0'; table[i].len = 0; }
    if (!root) return;
    char buf[CODE_SIZE];
    make_code_table_rec(root, table, buf, 0);
}

const char * get_char_code(unsigned char symbol, CodeEntry table[256]) {
    if (table[symbol].len == 0) return NULL;
    return table[symbol].bits;
}


void encode_file(const char *inname, const char *outname) {
    FILE *fin = fopen(inname, "rb");
    if (!fin) { perror("fopen input"); exit(1); }
    FILE *fout = fopen(outname, "wb");
    if (!fout) { perror("fopen output"); fclose(fin); exit(1); }

    unsigned long long freq[256];
    for (int i = 0; i < 256; ++i) freq[i] = 0ULL;

    int ch;
    unsigned long long orig_size = 0ULL;
    while ((ch = fgetc(fin)) != EOF) {
        unsigned char uc = (unsigned char)ch;
        freq[uc]++;
        orig_size++;
    }

    struct node_t *list = list_from_freq_array(freq);
    struct node_t *root = make_tree(list);

    CodeEntry table[256];
    make_code_table(root, table);

    if (fwrite(freq, sizeof(unsigned long long), 256, fout) != 256) {
        perror("fwrite freq");
        fclose(fin); fclose(fout); exit(1);
    }

    if (fwrite(&orig_size, sizeof(unsigned long long), 1, fout) != 1) {
        perror("fwrite size");
        fclose(fin); fclose(fout); exit(1);
    }

    fseek(fin, 0, SEEK_SET);
    unsigned char outbyte = 0;
    int bits_in_out = 0;

    while ((ch = fgetc(fin)) != EOF) {
        unsigned char uc = (unsigned char)ch;
        const char *code = get_char_code(uc, table);
        if (!code) {
            fprintf(stderr, "No code for symbol %u\n", uc);
            fclose(fin); fclose(fout); exit(1);
        }
        for (int i = 0; code[i] != '\0'; ++i) {
            int bit = (code[i] == '1') ? 1 : 0;
            outbyte = (unsigned char)((outbyte << 1) | bit);
            bits_in_out++;
            if (bits_in_out == 8) {
                if (fwrite(&outbyte, 1, 1, fout) != 1) { perror("fwrite data"); fclose(fin); fclose(fout); exit(1); }
                bits_in_out = 0;
                outbyte = 0;
            }
        }
    }

    if (bits_in_out > 0) {
        outbyte <<= (8 - bits_in_out);
        if (fwrite(&outbyte, 1, 1, fout) != 1) { perror("fwrite tail"); fclose(fin); fclose(fout); exit(1); }
    }

    fclose(fin);
    fclose(fout);
    printf("Encode: OK (written frequencies + %llu bytes encoded)\n", orig_size);
}

void decode_file(const char *inname, const char *outname) {
    FILE *fin = fopen(inname, "rb");
    if (!fin) { perror("fopen input"); exit(1); }
    FILE *fout = fopen(outname, "wb");
    if (!fout) { perror("fopen output"); fclose(fin); exit(1); }

    unsigned long long freq[256];
    if (fread(freq, sizeof(unsigned long long), 256, fin) != 256) {
        fprintf(stderr, "Invalid compressed file (freq)\n");
        fclose(fin); fclose(fout); exit(1);
    }
    unsigned long long orig_size = 0;
    if (fread(&orig_size, sizeof(unsigned long long), 1, fin) != 1) {
        fprintf(stderr, "Invalid compressed file (size)\n");
        fclose(fin); fclose(fout); exit(1);
    }

    struct node_t *list = list_from_freq_array(freq);
    struct node_t *root = make_tree(list);

    if (orig_size == 0) {
        fclose(fin); fclose(fout);
        printf("Decode: OK (empty original)\n");
        return;
    }

    struct node_t *cur = root;
    unsigned long long produced = 0ULL;
    int r;
    while (produced < orig_size && (r = fgetc(fin)) != EOF) {
        unsigned char byte = (unsigned char)r;
        for (int bit = 7; bit >= 0 && produced < orig_size; --bit) {
            int b = (byte >> bit) & 1;
            cur = (b == 0) ? cur->left : cur->right;
            if (!cur) {
                fprintf(stderr, "Decoding error: reached NULL node\n");
                fclose(fin); fclose(fout); exit(1);
            }
            if (!cur->left && !cur->right) {
                unsigned char outc = cur->symbol;
                if (fwrite(&outc, 1, 1, fout) != 1) { perror("fwrite decoded"); fclose(fin); fclose(fout); exit(1); }
                produced++;
                cur = root;
            }
        }
    }

    fclose(fin);
    fclose(fout);
    printf("Decode: OK (restored %llu bytes)\n", produced);
}


int main(int argc, char **argv) {
    if (argc < 4) {
        printf("Usage:\n"
               "  %s encode <input> <output>\n"
               "  %s decode <input> <output>\n", argv[0], argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "encode") == 0) {
        encode_file(argv[2], argv[3]);
    } else if (strcmp(argv[1], "decode") == 0) {
        decode_file(argv[2], argv[3]);
    } else {
        fprintf(stderr, "Unknown mode '%s'\n", argv[1]);
        return 1;
    }

    return 0;
}
