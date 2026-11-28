#include "../library/categories.h"

#include <stdio.h>
#include <string.h>

/* Print id, role, family for each patch id on stdin. One line, tab separated.
 * Empty role or family is a single '-'. Used to check the C tokenizer
 * against librarian/catalog.py on the real 1,718-patch bank.
 */

int main(void) {
    char line[160];
    while (fgets(line, (int)sizeof line, stdin)) {
        char family[64];
        char *nl = strchr(line, '\n');
        const char *role;
        if (nl) *nl = 0;
        if (line[0] == 0 || line[0] == '#') continue;
        if (line[strlen(line) - 1] == '\r') line[strlen(line) - 1] = 0;
        role = rmplr_role_name(rmplr_role_of(line));
        rmplr_family_of(line, family, (int)sizeof family);
        printf("%s\t%s\t%s\n", line, role[0] ? role : "-", family[0] ? family : "-");
    }
    return 0;
}
