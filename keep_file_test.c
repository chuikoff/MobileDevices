/* gcc keep_file_test.c -o keep_file_test && ./keep_file_test */
#include <stdio.h>
#include "keep_file.h"

static int fail(const char* msg)
{
	fprintf(stderr, "%s\n", msg);
	return 1;
}

int main(void)
{
	struct ReplaceAct a;

	if (!PhotoDeleteOk(0, 0))
		return fail("remove succeeded");
	if (PhotoDeleteOk(8, 0))
		return fail("info open failed is not a deleted file");
	if (PhotoDeleteOk(-1, 0))
		return fail("remove was not called");

	ReplaceDrops(0, 0, 1, &a);
	if (a.unpark || a.drop_backup || !a.drop_temp)
		return fail("park failed keeps the original and drops the temp");

	ReplaceDrops(1, 0, 0, &a);
	if (!a.unpark || a.drop_backup || a.drop_temp)
		return fail("restore failed keeps both copies");

	ReplaceDrops(1, 0, 1, &a);
	if (!a.unpark || a.drop_backup || !a.drop_temp)
		return fail("restore worked drops only the temp");

	ReplaceDrops(1, 1, 1, &a);
	if (a.unpark || !a.drop_backup || a.drop_temp)
		return fail("new name in place drops only the old bytes");

	if (!AfcDirDeleteOk(0))
		return fail("folder delete after every child");
	if (AfcDirDeleteOk(1))
		return fail("folder delete blocked by a child");

	return 0;
}
