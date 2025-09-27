#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <ctype.h>
#include <stdarg.h>

// Structure for booking information
typedef struct bookingInfo {
    int date;        // YYYYMMDD
    int time;        // HHMM
    float duration;  // Duration in hours (e.g., 2.5)
    int member;      // Member A to E (1-5)
    int priority;    // Priority (1: Event, 2: Reservation, 3: Parking, 4: Essentials)
    char essentials[7]; // Essentials reserved (e.g., "100000" for locker)
    bool fAccepted;  // Accepted under First Come First Served
    bool pAccepted;  // Accepted under Priority
    bool oAccepted;  // Accepted under Optimized (future use)
    struct bookingInfo *next;
} bookingInfo;

// Global head of the linked list
bookingInfo *head = NULL;

// Forward declarations
void generate_summary_report(FILE *report_file, int N, const char *mode);
void print_and_write(FILE *file, const char *format, ...);

// Error reporting helper
void report_error(const char *msg) {
    fprintf(stderr, "%s\n", msg);
}

// Parse member from string (e.g., "-member_A" -> 1)
int parse_member(const char *str) {
    if (strcmp(str, "-member_A") == 0 || strcmp(str, "–member_A") == 0) return 1;
    if (strcmp(str, "-member_B") == 0 || strcmp(str, "–member_B") == 0) return 2;
    if (strcmp(str, "-member_C") == 0 || strcmp(str, "–member_C") == 0) return 3;
    if (strcmp(str, "-member_D") == 0 || strcmp(str, "–member_D") == 0) return 4;
    if (strcmp(str, "-member_E") == 0 || strcmp(str, "–member_E") == 0) return 5;
    return 0; // Invalid member
}

// Parse date (e.g., "2025-05-10" -> 20250510)
int parse_date(const char *str) {
    int year, month, day;
    if (sscanf(str, "%d-%d-%d", &year, &month, &day) == 3) {
        return year * 10000 + month * 100 + day;
    }
    return 0; // Invalid date
}

// Parse time (e.g., "09:00" -> 900)
int parse_time(const char *str) {
    int hour, minute;
    if (sscanf(str, "%d:%d", &hour, &minute) == 2) {
        return hour * 100 + minute;
    }
    return -1; // Invalid time
}

// Parse duration (e.g., "2.0" -> 2.0)
float parse_duration(const char *str) {
    return atof(str);
}

// Check if two time slots overlap
bool is_time_overlap(int start1, int end1, int start2, int end2) {
    return (start2 < end1 && end2 > start1);
}

// Check for any overlapping booking, ignoring priority (for FCFS)
bool has_time_conflict(int date, int time, float duration) {
    bookingInfo *current = head;
    int new_end = time + (int)(duration * 100);
    while (current != NULL) {
        if (current->date == date) {
            int cur_end = current->time + (int)(current->duration * 100);
            if (is_time_overlap(current->time, cur_end, time, new_end)) {
                return true;
            }
        }
        current = current->next;
    }
    return false;
}

// Compute pAccepted for all bookings based on priority rules
void compute_pAccepted() {
    bookingInfo *current = head;
    // First, assume all bookings are accepted
    while (current != NULL) {
        current->pAccepted = true;
        current = current->next;
    }
    // Check for overlaps and resolve based on priority and order
    current = head;
    while (current != NULL) {
        if (!current->pAccepted) {
            current = current->next;
            continue; // Skip if already rejected
        }
        bookingInfo *other = current->next;
        while (other != NULL) {
            if (other->date == current->date) {
                int cur_start = current->time;
                int cur_end = cur_start + (int)(current->duration * 100);
                int other_start = other->time;
                int other_end = other_start + (int)(other->duration * 100);
                if (is_time_overlap(cur_start, cur_end, other_start, other_end)) {
                    if (other->priority < current->priority) {
                        current->pAccepted = false;
                        break;
                    } else if (current->priority < other->priority) {
                        other->pAccepted = false;
                    } else {
                        other->pAccepted = false;
                    }
                }
            }
            other = other->next;
        }
        current = current->next;
    }
}

// Insert booking into sorted list by date and time
void insert_into_sorted_list(bookingInfo **list_head, bookingInfo *new_booking) {
    bookingInfo *current = *list_head;
    bookingInfo *previous = NULL;
    while (current != NULL &&
           (current->date < new_booking->date ||
            (current->date == new_booking->date && current->time < new_booking->time))) {
        previous = current;
        current = current->next;
    }
    new_booking->next = current;
    if (previous == NULL) {
        *list_head = new_booking;
    } else {
        previous->next = new_booking;
    }
}

// Count number of reserved essentials
int get_essential_count(const char *essentials) {
    int count = 0;
    for (int i = 0; i < 6; i++) {
        if (essentials[i] == '1') count++;
    }
    return count;
}

// Set essentials based on command string
void set_essentials(char *essentials, const char *command, bool include_paired) {
    if (strstr(command, "locker") != NULL) {
        essentials[0] = '1';
        if (include_paired) essentials[1] = '1'; // Paired with umbrella
    }
    if (strstr(command, "umbrella") != NULL) {
        essentials[1] = '1';
        if (include_paired) essentials[0] = '1';
    }
    if (strstr(command, "battery") != NULL) {
        essentials[2] = '1';
        if (include_paired) essentials[3] = '1'; // Paired with cable
    }
    if (strstr(command, "cable") != NULL) {
        essentials[3] = '1';
        if (include_paired) essentials[2] = '1';
    }
    if (strstr(command, "valet") != NULL) {
        essentials[4] = '1';
        if (include_paired) essentials[5] = '1'; // Paired with inflationservice
    }
    if (strstr(command, "inflation") != NULL) {
        essentials[5] = '1';
        if (include_paired) essentials[4] = '1';
    }
}

// Create a new booking from command
bookingInfo* create_booking(char command[][100]) {
    bookingInfo *new_booking = malloc(sizeof(bookingInfo));
    if (!new_booking) return NULL;

    new_booking->member = parse_member(command[1]);
    if (new_booking->member == 0) {
        printf("Invalid member\n");
        free(new_booking);
        return NULL;
    }

    new_booking->date = parse_date(command[2]);
    if (new_booking->date == 0) {
        printf("Invalid date format\n");
        free(new_booking);
        return NULL;
    }

    new_booking->time = parse_time(command[3]);
    if (new_booking->time == -1) {
        printf("Invalid time format\n");
        free(new_booking);
        return NULL;
    }

    new_booking->duration = parse_duration(command[4]);
    if (new_booking->duration <= 0) {
        printf("Invalid duration\n");
        free(new_booking);
        return NULL;
    }

    strcpy(new_booking->essentials, "000000");
    if (strcmp(command[0], "addEvent") == 0) {
        new_booking->priority = 1;
        set_essentials(new_booking->essentials, command[5], true);
        set_essentials(new_booking->essentials, command[6], true);
        set_essentials(new_booking->essentials, command[7], true);
    } else if (strcmp(command[0], "addReservation") == 0) {
        new_booking->priority = 2;
        set_essentials(new_booking->essentials, command[5], true);
        set_essentials(new_booking->essentials, command[6], true);
        if (get_essential_count(new_booking->essentials) != 2) {
            printf("Invalid essentials format: need exactly 2 essentials which belong in a pair\n");
            free(new_booking);
            return NULL;
        }
    } else if (strcmp(command[0], "addParking") == 0) {
        new_booking->priority = 3;
        set_essentials(new_booking->essentials, command[5], true);
        set_essentials(new_booking->essentials, command[6], true);
        int count = get_essential_count(new_booking->essentials);
    } else if (strcmp(command[0], "bookEssentials") == 0) {
        new_booking->priority = 4;
        set_essentials(new_booking->essentials, command[5], true);
        set_essentials(new_booking->essentials, command[6], true);
    } else {
        printf("Invalid command\n");
        free(new_booking);
        return NULL;
    }

    new_booking->fAccepted = true;
    new_booking->pAccepted = false; // Will be computed later
    new_booking->oAccepted = false; // Future use
    new_booking->next = NULL;
    return new_booking;
}

// Trim trailing punctuation and whitespace
void rtrim(char *str) {
    if (!str) return;
    char *end = str + strlen(str) - 1;
    while (end > str && (ispunct((unsigned char)*end) || isspace((unsigned char)*end))) end--;
    *(end + 1) = '\0';
}

// Parse input string into command array
void parse_command(char command[][100], char *input) {
    for (int i = 0; i < 10; i++) command[i][0] = '\0';
    int i = 0;
    char *token = strtok(input, " ");
    while (token && i < 10) {
        if (i >= 5) { // Combine all remaining tokens for essentials
            strcpy(command[i], token);
            rtrim(command[i]);
            while ((token = strtok(NULL, " ")) != NULL) {
                char temp[100];
                strcpy(temp, token);
                rtrim(temp);
                if (strlen(command[i]) > 0) strcat(command[i], " ");
                strcat(command[i], temp);
            }
            break;
        } else {
            strcpy(command[i], token);
            rtrim(command[i]);
            i++;
            token = strtok(NULL, " ");
        }
    }
}

// Handle addBooking command
void add_booking_from_command(char command[][100], int write_fd) {
    bookingInfo *new_booking = create_booking(command);
    if (new_booking) {
        char buff[256];
        sprintf(buff, "done %d %d %.1f %d %d %s %d %d %d\n",
                new_booking->date, new_booking->time, new_booking->duration,
                new_booking->member, new_booking->priority, new_booking->essentials,
                new_booking->fAccepted, new_booking->pAccepted, new_booking->oAccepted);
        write(write_fd, buff, strlen(buff));
        free(new_booking);
    } else {
        write(write_fd, "fail\n", 5);
    }
}

void set_command_from_string(char command[][100], char *line) {
    for (int i = 0; i < 10; i++) {
        command[i][0] = '\0';
    }
    int i = 0;
    char *token = strtok(line, " ");
    while (token != NULL && i < 10) {
        strcpy(command[i], token);
        rtrim(command[i]);
        i++;
        token = strtok(NULL, " ");
    }
}

// Handle importBatch command
void import_batch(char command[][100], const char *filename, int write_fd) {
    FILE *file = fopen(filename + 1, "r"); // Skip '-' in "-batch.dat"
    if (!file) {
        printf("Failed to open batch file: %s\n", filename + 1);
        write(write_fd, "fail\n", 5);
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), file) != NULL) {
        line[strcspn(line, "\n")] = '\0'; // Remove newline
        line[strcspn(line, ";")] = '\0';  // Remove semicolon
        if (strlen(line) == 0) continue; // Skip empty lines
        set_command_from_string(command, line);
        if (strcmp(command[0], "addEvent") == 0 || 
            strcmp(command[0], "addReservation") == 0 || 
            strcmp(command[0], "addParking") == 0 || 
            strcmp(command[0], "bookEssentials") == 0) {
            add_booking_from_command(command, write_fd);
        } else {
            printf("Invalid command in batch file: %s\n", command[0]);
            write(write_fd, "fail\n", 5);
        }
    }
    write(write_fd, "batch_done\n", 11);
    fclose(file);
}

// Array for days in each month (non-leap year assumption)
static const int days_in_month[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

// Function to add days to a date
int add_days_to_date(int date, int days) {
    int year = date / 10000;
    int month = (date / 100) % 100;
    int day = date % 100;

    day += days;
    while (day > days_in_month[month - 1]) {
        day -= days_in_month[month - 1];
        month++;
        if (month > 12) {
            month = 1;
            year++;
        }
    }
    return year * 10000 + month * 100 + day;
}

// Print bookings for a member with file output
void print_booking(FILE *report_file, int member, bool is_accepted, const char *field) {
    bookingInfo *current = head;
    if (is_accepted) {
        print_and_write(report_file, "Member_%c has the following bookings:\n\n", 'A' + member - 1);
    } else {
        int count = 0;
        while (current) {
            bool accepted;
            if (strcmp(field, "fAccepted") == 0) {
                accepted = current->fAccepted;
            } else if (strcmp(field, "pAccepted") == 0) {
                accepted = current->pAccepted;
            } else {
                accepted = false;
            }
            if (current->member == member && accepted == is_accepted) count++;
            current = current->next;
        }
        switch (count) {
            case 0: print_and_write(report_file, "Member_%c (no booking rejected):\n\n", 'A' + member - 1); break;
            case 1: print_and_write(report_file, "Member_%c (there is 1 booking rejected):\n\n", 'A' + member - 1); break;
            default: print_and_write(report_file, "Member_%c (there are %d bookings rejected):\n\n", 'A' + member - 1, count);
        }
        current = head;
    }
    print_and_write(report_file, "Date         Start   End                      Type          Device\n");
    print_and_write(report_file, "===========================================================================\n");
    while (current) {
        bool accepted;
        if (strcmp(field, "fAccepted") == 0) {
            accepted = current->fAccepted;
        } else if (strcmp(field, "pAccepted") == 0) {
            accepted = current->pAccepted;
        } else {
            accepted = false;
        }
        if (current->member == member && accepted == is_accepted) {
            // Calculate start time in minutes
            int start_hour = current->time / 100;
            int start_min = current->time % 100;
            int start_min_total = start_hour * 60 + start_min;

            // Calculate duration in minutes
            int duration_min = (int)(current->duration * 60);

            // Calculate total minutes
            int total_min = start_min_total + duration_min;

            // Calculate days to add and remaining minutes
            int days_to_add = total_min / (24 * 60);
            int remaining_min = total_min % (24 * 60);

            // Calculate end time
            int end_hour = remaining_min / 60;
            int end_min = remaining_min % 60;

            // Calculate end date
            int end_date = add_days_to_date(current->date, days_to_add);

            // Format end string
            char end_str[30];
            if (days_to_add > 0) {
                sprintf(end_str, "%02d:%02d (+%d day%s)", end_hour, end_min, 
                        days_to_add, days_to_add > 1 ? "s" : "");
            } else {
                sprintf(end_str, "%02d:%02d", end_hour, end_min);
            }

            // Print booking details
            print_and_write(report_file, "%04d-%02d-%02d   %02d:%02d   %-20s   %-14s",
                           current->date / 10000, (current->date / 100) % 100, current->date % 100,
                           start_hour, start_min, end_str,
                           current->priority == 1 ? "Event" :
                           current->priority == 2 ? "Reservation" :
                           current->priority == 3 ? "Parking" : "*");

            // Print essentials
            bool has_essentials = false;
            for (int i = 0; i < 6; i++) {
                if (current->essentials[i] == '1') {
                    if (has_essentials) print_and_write(report_file, "\n%-58s", "");
                    else has_essentials = true;
                    print_and_write(report_file, "%s", 
                                   i == 0 ? "locker" :
                                   i == 1 ? "Umbrella" :
                                   i == 2 ? "Battery" :
                                   i == 3 ? "cable" :
                                   i == 4 ? "valetPark" : "InflationService");
                }
            }
            if (!has_essentials) print_and_write(report_file, "*");
            print_and_write(report_file, "\n");
        }
        current = current->next;
    }
    print_and_write(report_file, "\n");
}

// Print all bookings with mode validation and file output
void print_all_bookings(const char *mode) {
    FILE *report_file = fopen("SPMS_Report_G19.txt", "w");
    if (report_file == NULL) {
        printf("Error opening file!\n");
        return;
    }

    if (strcmp(mode, "-fcfs") == 0) {
        print_and_write(report_file, "*** Parking Booking - ACCEPTED / FCFS ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, true, "fAccepted");
        }
        print_and_write(report_file, "- End -\n");
        print_and_write(report_file, "===========================================================================\n");
        print_and_write(report_file, "*** Parking Booking - REJECTED / FCFS ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, false, "fAccepted");
        }
        print_and_write(report_file, "- End -\n");
        generate_summary_report(report_file, 3, mode);
    } else if (strcmp(mode, "-prio") == 0) {
        compute_pAccepted();
        print_and_write(report_file, "*** Parking Booking - ACCEPTED / PRIORITY ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, true, "pAccepted");
        }
        print_and_write(report_file, "- End -\n");
        print_and_write(report_file, "===========================================================================\n");
        print_and_write(report_file, "*** Parking Booking - REJECTED / PRIORITY ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, false, "pAccepted");
        }
        print_and_write(report_file, "- End -\n");
        generate_summary_report(report_file, 3, mode);
    } else if (strcmp(mode, "-ALL") == 0) {
        print_and_write(report_file, "*** Parking Booking - ACCEPTED / FCFS ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, true, "fAccepted");
        }
        print_and_write(report_file, "- End -\n");
        print_and_write(report_file, "===========================================================================\n");
        print_and_write(report_file, "*** Parking Booking - REJECTED / FCFS ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, false, "fAccepted");
        }
        print_and_write(report_file, "- End -\n");
        print_and_write(report_file, "===========================================================================\n");
        compute_pAccepted();
        print_and_write(report_file, "*** Parking Booking - ACCEPTED / PRIORITY ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, true, "pAccepted");
        }
        print_and_write(report_file, "- End -\n");
        print_and_write(report_file, "===========================================================================\n");
        print_and_write(report_file, "*** Parking Booking - REJECTED / PRIORITY ***\n\n");
        for (int member = 1; member <= 5; member++) {
            print_booking(report_file, member, false, "pAccepted");
        }
        print_and_write(report_file, "- End -\n");
        generate_summary_report(report_file, 3, mode);
    }

    fclose(report_file);
}

// Process command in child process
void process_command_in_child(char command[][100], int write_fd) {
    if (strcmp(command[0], "addEvent") == 0 ||
        strcmp(command[0], "addReservation") == 0 ||
        strcmp(command[0], "addParking") == 0 ||
        strcmp(command[0], "bookEssentials") == 0) {
        add_booking_from_command(command, write_fd);
    } else if (strcmp(command[0], "importBatch") == 0 || strcmp(command[0], "addBatch") == 0) {
        import_batch(command, command[1], write_fd);
    } else {
        write(write_fd, "fail\n", 5);
    }
}

// Structure to track the order of booking additions (for FCFS)
typedef struct addOrder {
    bookingInfo *booking;
    struct addOrder *next;
} addOrder;

addOrder *add_head = NULL;
addOrder *add_tail = NULL;

// Structure for time intervals (for utilization calculations)
typedef struct time_interval {
    int start;  // Start time in minutes since midnight
    int end;    // End time in minutes since midnight
} time_interval;

// Structure to track unique dates
typedef struct date_node {
    int date;
    struct date_node *next;
} date_node;

date_node *unique_dates = NULL;

// Structure for accepted bookings list (returned by simulation functions)
typedef struct accepted_list {
    bookingInfo *booking;
    struct accepted_list *next;
} accepted_list;

// Structure for interval nodes (to track slot occupancy per date)
typedef struct interval_node {
    int start;  // Start time in minutes
    int end;    // End time in minutes
    struct interval_node *next;
} interval_node;

// Global counters
int total_bookings = 0;  // Total number of valid bookings added
int invalid_count = 0;   // Total number of invalid requests

// Essential names for reporting
const char *essential_names[6] = {
    "locker", "umbrella", "battery", "cable", "valetpark", "inflationservice"
};

// Add unique date to the list
void add_unique_date(int date) {
    date_node *current = unique_dates;
    while (current != NULL) {
        if (current->date == date) return; // Date already exists
        current = current->next;
    }
    date_node *new_node = malloc(sizeof(date_node));
    new_node->date = date;
    new_node->next = unique_dates;
    unique_dates = new_node;
}

// Get the number of unique dates
int get_unique_date_count() {
    int count = 0;
    date_node *current = unique_dates;
    while (current != NULL) {
        count++;
        current = current->next;
    }
    return count;
}

// Compare bookings for PRIO sorting
int compare_bookings(const void *a, const void *b) {
    bookingInfo *ba = *(bookingInfo**)a;
    bookingInfo *bb = *(bookingInfo**)b;
    if (ba->priority != bb->priority) return ba->priority - bb->priority; // Lower priority number = higher priority
    return ba->time - bb->time; // Tiebreak by time
}

// Compare time intervals for merging
int compare_time_intervals(const void *a, const void *b) {
    time_interval *ia = (time_interval *)a;
    time_interval *ib = (time_interval *)b;
    return ia->start - ib->start;
}

// Merge overlapping intervals and return total hours
float merge_intervals(time_interval *intervals, int count) {
    if (count == 0) return 0.0;
    qsort(intervals, count, sizeof(time_interval), compare_time_intervals);
    float total = 0.0;
    int current_start = intervals[0].start;
    int current_end = intervals[0].end;
    for (int i = 1; i < count; i++) {
        if (intervals[i].start <= current_end) {
            if (intervals[i].end > current_end) current_end = intervals[i].end;
        } else {
            total += (current_end - current_start) / 60.0; // Convert minutes to hours
            current_start = intervals[i].start;
            current_end = intervals[i].end;
        }
    }
    total += (current_end - current_start) / 60.0;
    return total;
}

// Free accepted list
void free_accepted_list(accepted_list *list) {
    while (list != NULL) {
        accepted_list *temp = list;
        list = list->next;
        free(temp);
    }
}

// Free interval list
void free_interval_list(interval_node *list) {
    while (list != NULL) {
        interval_node *temp = list;
        list = list->next;
        free(temp);
    }
}

// Simulate FCFS scheduling for N slots
accepted_list *get_fcfs_accepted(int N) {
    accepted_list *accepted = NULL;
    accepted_list *accepted_tail = NULL;
    bookingInfo *current = head;
    while (current != NULL) {
        if (current->fAccepted) { // Use precomputed fAccepted from original logic
            accepted_list *new_node = malloc(sizeof(accepted_list));
            new_node->booking = current;
            new_node->next = NULL;
            if (accepted_tail == NULL) {
                accepted = accepted_tail = new_node;
            } else {
                accepted_tail->next = new_node;
                accepted_tail = new_node;
            }
        }
        current = current->next;
    }
    return accepted;
}

// Simulate PRIO scheduling by recomputing pAccepted
accepted_list *get_prio_accepted(int N) {
    compute_pAccepted(); // This resets pAccepted based on priority and conflicts
    accepted_list *accepted = NULL;
    accepted_list *accepted_tail = NULL;
    bookingInfo *current = head;
    while (current != NULL) {
        if (current->pAccepted) { // Use recomputed pAccepted
            accepted_list *new_node = malloc(sizeof(accepted_list));
            new_node->booking = current;
            new_node->next = NULL;
            if (accepted_tail == NULL) {
                accepted = accepted_tail = new_node;
            } else {
                accepted_tail->next = new_node;
                accepted_tail = new_node;
            }
        }
        current = current->next;
    }
    return accepted;
}

// Calculate utilization for parking slots and essentials
void calculate_utilization(accepted_list *accepted, int N, float *slot_util, float util[6]) {
    int unique_days = get_unique_date_count();
    float total_slot_hours = N * unique_days * 24.0;
    float slot_hours_used = 0.0;
    float essential_hours[6] = {0.0};
    date_node *date_current = unique_dates;
    while (date_current != NULL) {
        int date = date_current->date;
        time_interval intervals[6][100]; // Max 100 bookings per date per essential
        int counts[6] = {0};
        accepted_list *current = accepted;
        while (current != NULL) {
            bookingInfo *b = current->booking;
            if (b->date == date) {
                slot_hours_used += b->duration;
                int start_min = (b->time / 100) * 60 + (b->time % 100);
                int end_min = start_min + (int)(b->duration * 60);
                for (int i = 0; i < 6; i++) {
                    if (b->essentials[i] == '1' && counts[i] < 100) {
                        intervals[i][counts[i]].start = start_min;
                        intervals[i][counts[i]].end = end_min;
                        counts[i]++;
                    }
                }
            }
            current = current->next;
        }
        for (int i = 0; i < 6; i++) {
            essential_hours[i] += merge_intervals(intervals[i], counts[i]);
        }
        date_current = date_current->next;
    }
    *slot_util = (slot_hours_used / total_slot_hours) * 100.0;
    float total_hours = unique_days * 24.0;
    for (int i = 0; i < 6; i++) {
        util[i] = (essential_hours[i] / total_hours) * 100.0;
    }
}

// Track booking addition for analyzer
void analyzer_track_booking(bookingInfo *new_booking) {
    addOrder *new_node = malloc(sizeof(addOrder));
    new_node->booking = new_booking;
    new_node->next = NULL;
    if (add_tail == NULL) {
        add_head = add_tail = new_node;
    } else {
        add_tail->next = new_node;
        add_tail = new_node;
    }
    add_unique_date(new_booking->date);
    total_bookings++;
}

// Function to print and write to file
void print_and_write(FILE *file, const char *format, ...) {
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    va_start(args, format);
    vfprintf(file, format, args);
    va_end(args);
}

// Generate summary report
void generate_summary_report(FILE *report_file, int N, const char *mode) {
    accepted_list *fcfs_accepted = get_fcfs_accepted(N);
    accepted_list *prio_accepted = get_prio_accepted(N);

    int fcfs_count = 0, prio_count = 0;
    accepted_list *temp = fcfs_accepted;
    while (temp != NULL) { fcfs_count++; temp = temp->next; }
    temp = prio_accepted;
    while (temp != NULL) { prio_count++; temp = temp->next; }

    float fcfs_slot_util, prio_slot_util;
    float fcfs_util[6], prio_util[6];
    calculate_utilization(fcfs_accepted, N, &fcfs_slot_util, fcfs_util);
    calculate_utilization(prio_accepted, N, &prio_slot_util, prio_util);

    int valid_bookings = total_bookings;
    double valid_percentage = (total_bookings > 0) ? ((double)valid_bookings / (total_bookings + invalid_count) * 100) : 0;
    double fcfs_assigned_percentage = (valid_bookings > 0) ? ((double)fcfs_count / valid_bookings * 100) : 0;
    double fcfs_rejected_percentage = (valid_bookings > 0) ? ((double)(valid_bookings - fcfs_count) / valid_bookings * 100) : 0;
    double prio_assigned_percentage = (valid_bookings > 0) ? ((double)prio_count / valid_bookings * 100) : 0;
    double prio_rejected_percentage = (valid_bookings > 0) ? ((double)(valid_bookings - prio_count) / valid_bookings * 100) : 0;

    print_and_write(report_file, "*** Parking Booking Manager – Summary Report ***\n\n");
    print_and_write(report_file, " Performance:\n\n");

    if (strcmp(mode, "-fcfs") == 0 || strcmp(mode, "-ALL") == 0) {
        print_and_write(report_file, " For FCFS:\n");
        print_and_write(report_file, " \tTotal Number of Bookings Received: %d(%.2f%%)\n", valid_bookings, valid_percentage);
        print_and_write(report_file, " \t      Number of Bookings Assigned: %d(%.2f%%)\n", fcfs_count, fcfs_assigned_percentage);
        print_and_write(report_file, " \t      Number of Bookings Rejected: %d(%.2f%%)\n", valid_bookings - fcfs_count, fcfs_rejected_percentage);
        print_and_write(report_file, "\n");
        print_and_write(report_file, " \tUtilization of Time Slot:\n");
        print_and_write(report_file, " \t\tParking Slots – %.1f%%\n", fcfs_slot_util);
        for (int i = 0; i < 6; i++) {
            print_and_write(report_file, "\t\t%s – %.1f%%\n", essential_names[i], fcfs_util[i]);
        }
        print_and_write(report_file, "\n");
        print_and_write(report_file, " \tInvalid request(s) made: %d\n\n", invalid_count);
    }

    if (strcmp(mode, "-prio") == 0 || strcmp(mode, "-ALL") == 0) {
        print_and_write(report_file, " For PRIO:\n");
        print_and_write(report_file, " \tTotal Number of Bookings Received: %d(%.2f%%)\n", valid_bookings, valid_percentage);
        print_and_write(report_file, " \t      Number of Bookings Assigned: %d(%.2f%%)\n", prio_count, prio_assigned_percentage);
        print_and_write(report_file, " \t      Number of Bookings Rejected: %d(%.2f%%)\n", valid_bookings - prio_count, prio_rejected_percentage);
        print_and_write(report_file, "\n");
        print_and_write(report_file, " \tUtilization of Time Slot:\n");
        print_and_write(report_file, " \t\tParking Slots – %.1f%%\n", prio_slot_util);
        for (int i = 0; i < 6; i++) {
            print_and_write(report_file, "\t\t%s – %.1f%%\n", essential_names[i], prio_util[i]);
        }
        print_and_write(report_file, "\n");
        print_and_write(report_file, " \tInvalid request(s) made: %d\n\n", invalid_count);
    }

    free_accepted_list(fcfs_accepted);
    free_accepted_list(prio_accepted);
}

// Handle output from child process
void handle_child_output(int read_fd) {
    FILE *pipe = fdopen(read_fd, "r");
    if (!pipe) {
        report_error("Failed to open pipe stream");
        close(read_fd);
        return;
    }

    char buff[256];
    while (fgets(buff, sizeof(buff), pipe) != NULL) {
        buff[strcspn(buff, "\n")] = '\0';
        if (strncmp(buff, "done", 4) == 0) {
            bookingInfo *new_booking = malloc(sizeof(bookingInfo));
            sscanf(buff + 5, "%d %d %f %d %d %6s %d %d %d",
                   &new_booking->date, &new_booking->time, &new_booking->duration,
                   &new_booking->member, &new_booking->priority, new_booking->essentials,
                   (int*)&new_booking->fAccepted, (int*)&new_booking->pAccepted,
                   (int*)&new_booking->oAccepted);
            new_booking->next = NULL;

            // Recompute fAccepted based on current head
            new_booking->fAccepted = true;
            bookingInfo *current = head;
            int new_end = new_booking->time + (int)(new_booking->duration * 100);
            while (current != NULL) {
                if (current->date == new_booking->date && current->fAccepted) {
                    int cur_end = current->time + (int)(current->duration * 100);
                    if (is_time_overlap(current->time, cur_end, new_booking->time, new_end)) {
                        new_booking->fAccepted = false;
                        break;
                    }
                }
                current = current->next;
            }

            // Insert after conflict check and track for analyzer
            insert_into_sorted_list(&head, new_booking);
            analyzer_track_booking(new_booking);
            
            // printf("Added booking for Member_%c: %s on %d at %d for %.1f hours, priority %d, "
            //        "essentials %s, fAccepted: %s\n",
            //        'A' + new_booking->member - 1,
            //        new_booking->priority == 1 ? "Event" :
            //        new_booking->priority == 2 ? "Reservation" :
            //        new_booking->priority == 3 ? "Parking" : "Essentials",
            //        new_booking->date, new_booking->time, new_booking->duration,
            //        new_booking->priority, new_booking->essentials,
            //        new_booking->fAccepted ? "true" : "false");
            
        } else if (strncmp(buff, "fail", 4) == 0) {
            invalid_count++;
            printf("Operation failed\n");
        } else if (strncmp(buff, "batch_done", 10) == 0) {
            break; // End of batch processing
        }
    }
    fclose(pipe);
}

// Execute command using fork and pipe
void execute_command(char command[][100]) {
    int fd[2];
    if (pipe(fd) < 0) {
        report_error("Pipe creation failed");
        exit(1);
    }
    pid_t pid = fork();
    if (pid < 0) {
        report_error("Fork failed");
        exit(1);
    } else if (pid == 0) { // Child
        close(fd[0]); // Close read end
        process_command_in_child(command, fd[1]);
        close(fd[1]);
        exit(0);
    } else { // Parent
        close(fd[1]); // Close write end
        handle_child_output(fd[0]);
        close(fd[0]);
        wait(NULL);
        /*
        printf("DEBUG: After '%s' - total_bookings = %d, invalid_count = %d, sum = %d\n", 
               command[0], total_bookings, invalid_count, total_bookings + invalid_count);
        */
    }
}

// Main function
int main() {
    printf("~~ WELCOME TO PolyU ~~\n");
    while (true) {
        printf("Please enter booking: ");
        char line[100];
        scanf(" %[^\n]", line);
        char command[10][100];
        parse_command(command, line);
        printf("\n");

        if (strcmp(command[0], "printBookings") == 0) {
            if (command[1][0] != '\0') {
                print_all_bookings(command[1]);
            } else {
                printf("Missing option for printBookings\n");
            }
        } else if (strcmp(command[0], "endProgram") == 0) {
            break;
        } else {
            execute_command(command);
        }
    }
    printf("Bye!\n");
    return 0;
}