/* gcc wpd_rename_ok_test.c -o wpd_rename_ok_test && ./wpd_rename_ok_test */
#include <stdio.h>
#include "wpd_rename_ok.h"

/* E_FAIL as a 32-bit HRESULT, sign-extended. */
static long efail(void)
{
	return (long)(int)0x80004005;
}

int main(void)
{
	long fail=efail();
	if (!WpdOrigNameSet(0, fail)) {
		fprintf(stderr, "both properties written\n");
		return 1;
	}
	if (!WpdOrigNameSet(1, 0)) {
		fprintf(stderr, "original file name written\n");
		return 1;
	}
	if (WpdOrigNameSet(1, fail)) {
		fprintf(stderr, "name only\n");
		return 1;
	}
	if (WpdOrigNameSet(fail, 0)) {
		fprintf(stderr, "nothing written\n");
		return 1;
	}
	return 0;
}
