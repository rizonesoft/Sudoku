/* The real store with a folder of the test in place of the user's own. */
#include <impossible/file.h>
im_result test_folder(const char *name, char **out);
#define im_app_data_dir test_folder
#include "../src/store_file.c"
