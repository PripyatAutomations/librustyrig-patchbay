/* SPDX-License-Identifier: MIT */
/* Example of using a RustyRig patchbay block in another C program.
 * No GTK, rrclient, rrserver, graph editor, DSP or radio stack required.
 * Build: cc -Wall -I../include control-cli.c -o control-cli
 *         $(pkg-config --cflags --libs librustyrig-patchbay)
 * Usage: ./control-cli /usr/lib/<triplet>/rustyrig/patchbay 7 3
 */
#include <rrpb/loader.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s MODULE_DIR A B\n",argv[0]);
        return 2;
    }
    rrpb_registry *registry=rrpb_registry_new(NULL);
    if(!registry)return 1;
    unsigned rejected=0;
    rrpb_registry_scan(registry,argv[1],&rejected);
    rrpb_lease *lease=rrpb_registry_acquire(registry,"gate:AND");
    if(!lease || !rrpb_lease_control(lease)) {
        fprintf(stderr,"No compatible logic module (rejected: %u)\n",rejected);
        rrpb_lease_release(lease);
        rrpb_registry_free(registry);
        return 1;
    }
    double in[]={atof(argv[2]),atof(argv[3])},out=0;
    const rrpb_control_api_v1 *api=rrpb_lease_control(lease);
    bool ok=api->evaluate("gate:AND",in,2,&out);
    if(ok)printf("AND: %.1f V\n",out);
    rrpb_lease_release(lease);
    rrpb_registry_free(registry);
    return ok ? 0 : 1;
}
