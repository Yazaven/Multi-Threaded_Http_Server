#include "m_http.h"

/* parse_http_request(...)
 *
 *	Parses a HTTP request string to obtain information such as: method, file path, version, etc.
 *	
 *	Returns 1 if the request follows HTTP request format and the parsing is sucessful.
 *	Returns 0 otherwise.	
 *
 *	The response object in the parameter list will be updated accordingly (e.g. the HTTP version, status code, reason_phrase and message_body).
 *
 *
 *	Currently, we do not support getting header information
 */
int parse_http_request(struct http_request_s * request_obj, char * request_str, struct http_response_s * response_obj)
{
	char m_method[20], m_url[500], m_protocol[20];
	char relative_path[510] = ".";
	char *request_line_end, *headers_start, *headers_end;

	if (!request_str) {
		set_status_code_error(response_obj, 400, "400 Bad Request", "Your request does not follow HTTP format");
		return 0;
	}

	// Find the end of the first line
	request_line_end = strstr(request_str, "\r\n");
	if (!request_line_end) {
		set_status_code_error(response_obj, 400, "400 Bad Request", "Malformed request line.");
		return 0;
	}

	*request_line_end = '\0';
	int items = sscanf(request_str, "%19s %499s %19s", m_method, m_url, m_protocol);
	*request_line_end = '\r'; 
	if (items != 3) {
		set_status_code_error(response_obj, 400, "400 Bad Request", "Malformed request line.");
		return 0;
	}

	if(find_str_index(METHOD_LIST, NUM_METHOD_TYPE, m_method) < 0)
	{
		set_status_code_error(response_obj, 501, "501 Not Implemented", "Method name is invalid or it is not implemented on this server");
		return 0;
	}
	request_obj->method = copy_str_dynamic(m_method);

	if(strcasestr(m_protocol, "HTTP") == NULL)
	{
		set_status_code_error(response_obj, 505, "505 HTTP Version Not Supported", "The protocol is not HTTP. This server can only handle HTTP requests");
		return 0;
	}
	request_obj->version = copy_str_dynamic(m_protocol);

	int index;
	if(strcasestr(m_url, "HTTP://") != NULL)
	{
		index = find_occurrence_index(m_url, '/', 3);		
	}
	else
		index = 0;
	
	strcat(relative_path, m_url + index);
	request_obj->path = copy_str_dynamic(relative_path); 

	if(request_obj->method == NULL || request_obj->version == NULL || request_obj->path == NULL)
	{
		set_status_code_error(response_obj, 500, "500 Internal Server Error", "Memory allocation in the server failed");
		return 0;
	}

	// --- Headers & Body ---
	headers_start = request_line_end + 2; // Move past "\r\n"
	headers_end = strstr(headers_start, "\r\n\r\n");

	if (headers_end) {
		// Parse headers between headers_start and headers_end
		char *current_header = headers_start;
		while (current_header < headers_end) {
			char *next_header = strstr(current_header, "\r\n");
			if (!next_header || next_header > headers_end) break;

			if (strncasecmp(current_header, "Content-Length:", 15) == 0) {
				request_obj->content_length = atol(current_header + 15);
			}
			current_header = next_header + 2;
		}

		request_obj->message_body = headers_end + 4;
	}
	return 1;
}

struct http_request_s * create_request_struct()
{
	struct http_request_s * new_obj = (struct http_request_s *) malloc(sizeof(struct http_request_s));
	int index;

	new_obj->method = NULL;
	new_obj->path = NULL;
	new_obj->version = NULL;
	new_obj->content_length = 0;
	new_obj->message_body = NULL;
	for(index = 0; index < NUM_REQUEST_HEADER_TYPE; index++)
		new_obj->request_header[index] = NULL;

	return new_obj;	
}

void delete_request(struct http_request_s ** request_obj)
{
	int index;
	free((*request_obj)->method);
	free((*request_obj)->path);
	free((*request_obj)->version);
	// message_body is a pointer into the original request string, so it's not freed here.
	// The caller who allocated the request string is responsible for it.
	for(index = 0; index < NUM_REQUEST_HEADER_TYPE; index++)
		free((*request_obj)->request_header[index]);

	free(*request_obj);
	*request_obj = NULL;	
}

int exec_http_request(struct http_request_s * request_obj, struct http_response_s * response_obj)
{
	int error_code;
	char *file_content;
	long file_size;
	
	if(strcasecmp(request_obj->method, "GET") == 0)
	{
		file_content = read_whole_file(request_obj->path, &error_code, &file_size);

		if(error_code == 0)
		{
			printf("Sucess in exec\n");
			/* Reading file content is successful */
			response_obj->content_type = copy_str_dynamic(get_mime_type(request_obj->path));
			response_obj->content_length = file_size;
			
			response_obj->message_body = file_content;
			response_obj->status_code = 200;
			response_obj->reason_phrase = copy_str_dynamic("200 OK");
		}
		else
		{
			if(error_code == 1)
			{
				switch(errno)
				{
					case ENAMETOOLONG:
						set_status_code_error(response_obj, 414, "414 Request-URI Too Long", "Your Request URI or path name is too long to be handled on this server.");
						break;
					case EOVERFLOW:
						set_status_code_error(response_obj, 413, "413 Request Entity Too Large", "Your requested file is too large to be opened on this server.");
						break;
					case ENOENT:
						set_status_code_error(response_obj, 404, "404 Not Found", "Your requested file cannot be found on this server.");
				}
			}
			else
				set_status_code_error(response_obj, 500, "500 Internal Server Error", "Memory allocation on this server failed.");
			return 0;
		}
	}
	else if(strcasecmp(request_obj->method, "HEAD") == 0)
	{
		file_content = read_whole_file(request_obj->path, &error_code, &file_size);

		if(error_code == 0)
		{
			free(file_content); 
			response_obj->content_type = copy_str_dynamic(get_mime_type(request_obj->path));
			response_obj->content_length = file_size;
			response_obj->message_body = NULL; 
			response_obj->status_code = 200;
			response_obj->reason_phrase = copy_str_dynamic("200 OK");
		}
		else
		{
			if(error_code == 1)
			{
				if(errno == ENOENT)
					set_status_code_error(response_obj, 404, "404 Not Found", "Your requested file cannot be found on this server.");
			}
			else
				set_status_code_error(response_obj, 500, "500 Internal Server Error", "Memory allocation on this server failed.");
			return 0;
		}
	}
	else if(strcasecmp(request_obj->method, "PUT") == 0)
	{
		if (request_obj->content_length > 0 && request_obj->message_body) {
			int file_existed = (access(request_obj->path, F_OK) != -1);

			FILE *fp = fopen(request_obj->path, "wb");
			if (fp) {
				size_t written = fwrite(request_obj->message_body, 1, request_obj->content_length, fp);
				fclose(fp);

				if (written == request_obj->content_length) {
					if (file_existed) {
						// Existing resource updated
						response_obj->status_code = 204;
						response_obj->reason_phrase = copy_str_dynamic("No Content");
					} else {
						// New resource created
						response_obj->status_code = 201;
						response_obj->reason_phrase = copy_str_dynamic("Created");
					}
					response_obj->content_length = 0;
					response_obj->message_body = NULL;
				} else {
					// fwrite failed
					set_status_code_error(response_obj, 500, "500 Internal Server Error", "Failed to write to file on server.");
				}
			} else {
				// fopen failed, likely a permissions or path issue. 403 is more appropriate than 500.
				if (errno == EACCES) {
					set_status_code_error(response_obj, 403, "403 Forbidden", "You are not authorized to write to the specified location.");
				} else {
					set_status_code_error(response_obj, 500, "500 Internal Server Error", "Could not open file for writing on server.");
				}
			}
		} else {
			set_status_code_error(response_obj, 400, "400 Bad Request", "PUT request requires a Content-Length and a message body.");
		}
	}
	else if(strcasecmp(request_obj->method, "DELETE") == 0)
	{
		if (access(request_obj->path, F_OK) != -1) {
			if (remove(request_obj->path) == 0) {
				// Deletion successful
				response_obj->status_code = 204;
				response_obj->reason_phrase = copy_str_dynamic("No Content");
				response_obj->content_length = 0;
				response_obj->message_body = NULL;
			} else {
				// Failed to delete, likely permissions
				if (errno == EACCES) {
					set_status_code_error(response_obj, 403, "403 Forbidden", "You are not authorized to delete the specified resource.");
				} else {
					set_status_code_error(response_obj, 500, "500 Internal Server Error", "Could not delete resource on server.");
				}
			}
		} else {
			// File doesn't exist
			set_status_code_error(response_obj, 404, "404 Not Found", "The resource to be deleted was not found.");
		}
	}
	else if(strcasecmp(request_obj->method, "POST") == 0)
	{
		if (request_obj->content_length > 0 && request_obj->message_body) {
			// For this example, we save the post to a file in the current directory
			char filename[256];
			sprintf(filename, "post_%ld.upload", (long)time(NULL));
			FILE *fp = fopen(filename, "wb");
			if (fp) {
				fwrite(request_obj->message_body, 1, request_obj->content_length, fp);
				fclose(fp);

				char success_msg[512];
				sprintf(success_msg, "<h1>Success</h1><p>Data saved to %s</p>", filename);
				response_obj->message_body = copy_str_dynamic(success_msg);
				response_obj->status_code = 201;
				response_obj->reason_phrase = copy_str_dynamic("201 Created");
				response_obj->content_type = copy_str_dynamic("text/html");
				response_obj->content_length = strlen(response_obj->message_body);
			} else {
				set_status_code_error(response_obj, 500, "500 Internal Server Error", "Could not save posted data on server.");
			}
		} else {
			set_status_code_error(response_obj, 400, "400 Bad Request", "POST request requires a Content-Length and a message body.");
		}
	}
	else if(strcasecmp(request_obj->method, "OPTIONS") == 0)
	{
		response_obj->status_code = 204; // No Content
		response_obj->reason_phrase = copy_str_dynamic("No Content");
		response_obj->add_allow_header = 1;
	}
	else
	{
		/* For other valid methods like TRACE, CONNECT that we don't support */
		set_status_code_error(response_obj, 501, "501 Not Implemented", "The server does not support the requested method.");
		return 0;
	}
	return 1;
}

struct http_response_s * create_response_struct()
{
	struct http_response_s * new_obj = (struct http_response_s *) malloc(sizeof(struct http_response_s));
	int index;

	new_obj->version = NULL;
	new_obj->status_code = 0;
	new_obj->reason_phrase = NULL;
	new_obj->message_body = NULL;
	new_obj->content_type = NULL;
	new_obj->content_length = 0;
	new_obj->add_allow_header = 0;

	for(index = 0; index < NUM_RESPONSE_HEADER_TYPE; index++)
		new_obj->response_header[index] = NULL;

	return new_obj;
}

void delete_response(struct http_response_s ** response_obj)
{
	int index;

	free((*response_obj)->version);
	free((*response_obj)->reason_phrase);
	free((*response_obj)->message_body);
	free((*response_obj)->content_type);

	for(index = 0; index < NUM_RESPONSE_HEADER_TYPE; index++)
		free((*response_obj)->response_header[index]);

	free(*response_obj);
	*response_obj = NULL;	
}

/* 
 * Set status_code, reason_phrase, error_message of the http_response_s structure based on input parameters 
 *
 */
void set_status_code_error(struct http_response_s *response_obj, int status_code, char * reason_phrase, char * error_message)
{
	response_obj->status_code = status_code;
	response_obj->reason_phrase = copy_str_dynamic(reason_phrase);
	response_obj->message_body = generate_html_error_page(reason_phrase, error_message);
	response_obj->content_type = copy_str_dynamic("text/html");
	if (response_obj->message_body) {
		response_obj->content_length = strlen(response_obj->message_body);
	} else {
		response_obj->content_length = 0;
	}
}

/* Get a text representing the response object. This is for sending purpose */
char * get_response_text(struct http_response_s *response_obj, int *out_len)
{
	char *response_text = NULL;
	char *status_line = NULL;
	char headers[MAX_LENGTH_RESPONSE] = "";
	int required_size = 0;
	char *p;

	// Format status line
	asprintf(&status_line, "%s %d %s\r\n", response_obj->version, response_obj->status_code, response_obj->reason_phrase);

	// Add Allow header for OPTIONS requests
	if (response_obj->add_allow_header) {
		snprintf(headers + strlen(headers), sizeof(headers) - strlen(headers), "Allow: GET, HEAD, POST, PUT, DELETE, OPTIONS\r\n");
	}

	// Add other headers
	if (response_obj->content_type) {
		snprintf(headers + strlen(headers), sizeof(headers) - strlen(headers), "Content-Type: %s\r\n", response_obj->content_type);
	}
	// Always include Content-Length for compliance, even if 0.
	snprintf(headers + strlen(headers), sizeof(headers) - strlen(headers), "Content-Length: %ld\r\n", response_obj->content_length);

	// Calculate total size and allocate memory
	required_size = strlen(status_line) + strlen(headers) + strlen("\r\n") + response_obj->content_length + 1;
	response_text = (char *) malloc(required_size);
	if (!response_text) {
		free(status_line);
		return NULL;
	}

	// Construct the final response string using memcpy for binary safety
	p = response_text;
	memcpy(p, status_line, strlen(status_line)); p += strlen(status_line);
	memcpy(p, headers, strlen(headers)); p += strlen(headers);
	memcpy(p, "\r\n", 2); p += 2;
	if (response_obj->message_body && response_obj->content_length > 0) {
		memcpy(p, response_obj->message_body, response_obj->content_length);
		p += response_obj->content_length;
	}
	*p = '\0'; // Null-terminate

	free(status_line);
	
	if (out_len) *out_len = required_size - 1; // Exclude the null terminator from the send length

	return response_text;
}
