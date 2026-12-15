#define P_IF (P_UNDEF + 1)
#define P_ELIF (P_UNDEF + 2)
#define P_TAKEN (P_UNDEF + 3)
#define P_NULL (P_UNDEF + 4)

extern int Pp_line;
int scan_condition(int expand);
