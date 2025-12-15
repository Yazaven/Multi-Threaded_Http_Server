#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void print_user_error(char *message, char *detail);
void print_system_error(char *message);

int find_str_index(char *strArr[], int numStr, char *str);

int find_occurence_index(char *str, char character, int occurence);

int count_occurence(char *str, char character);

char * copy_str_dynamic(char * originalStr);

char * read_whole_file(char * relative_path, int *error_code, long *file_size);

char * generate_html_error_page(char *header, char *error_message);
 
const char * get_mime_type(const char *path);
