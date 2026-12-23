/* What host_needs.dll imports from. It is built into a folder of its own, where nothing looks for it. */
__declspec(dllexport) int host_gone_value(void);

int host_gone_value(void) {
    return 1;
}
