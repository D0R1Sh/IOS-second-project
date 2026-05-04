/* system libs */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <stdarg.h> //va_list
#include <fcntl.h> //sems statuses (EEXIST)

/* memory libs */
#include <sys/mman.h>
#include <semaphore.h>
#include <unistd.h>
#include <sys/wait.h>

/* colors */
#define RED     "\x1b[31m"
#define BLUE    "\x1b[34m"
#define CRESET   "\x1b[0m"
#define BOLD     "\x1b[1m"
#define REGULAR  "\033[0m"

/* define shared memory properties */
#define SHM_NAME "/xdorosv00_proj2_sems" //define shared memory 'file' name
#define SHM_SIZE sizeof(shm_t)

FILE *file;

// define semaphores
typedef struct semaphores_t {
    sem_t* log_mutex;

    sem_t* cart_arrived;

    sem_t* boarding_start;
    sem_t* boarding_end;

    sem_t* leaving_start;
    sem_t* leaving_end;

    sem_t* cart_left;
    sem_t* cart_order[10];
} semaphores_t;

// define shared memory structure
typedef struct shm {
    int action_counter;
    int V, N, K, TV, TN, O;
    semaphores_t sems;
    int ppl_waiting;
    int departure_counter;
} shm_t;

// define shared memory params
typedef struct shm_data_t {
    int shm_fd;
    shm_t* shm_data_pointer;
} shm_data_t;


/*#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=-DECLARATIONS-=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#*/
void usage(void);
void error(char* msg);

void sems_cleanup(shm_t* shm);
void semaphore_init(shm_t* shm_data);
void memory_cleanup(const shm_data_t* shm_data);
shm_data_t create_shared_memory(void);

int parse_int(const char *s, int min, int max, int *result);
int check_params(int argc, char **argv, shm_t *shm_data);

void dispatcher_process(const shm_data_t* shm);
void cart_process(shm_t* shm_data, int cart_id);
void passenger_process(shm_t* shm_data, int passenger_id);
/*#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=-DECLARATIONS-=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#=#*/


void usage(void) {
    fprintf(stderr, BOLD BLUE "USAGE:\n" REGULAR CRESET);
    fprintf(stderr, BOLD "./proj2 V N K TA TP O \n• V: počet vozíků, 0<V<10 \n"
            "• N: počet návštěvníků, 0<N<10000\n• K: kapacita vozíku, 4<=K<=40\n"
            "• TV: Doba jízdy vozíku po dráze v mikrosekundách, 0<=TV<=1000\n"
            "• TN: Maximální doba, než návštěvník dojde do fronty v mikrosekundách, 0<=TN<=1000\n"
            "• O: Minimální časový odstup vozíků, 0<O<=100 \n" CRESET);
}


void error(char* msg) {
    fprintf(stderr, RED "ERROR: %s\n" REGULAR, msg);
    exit(1);
}


void sems_cleanup(shm_t* shm) {
    if (shm == NULL) error("Invalid shared memory pointer for semaphore cleanup");

    sem_close(shm->sems.log_mutex);
    sem_close(shm->sems.boarding_start);
    sem_close(shm->sems.boarding_end);
    sem_close(shm->sems.leaving_start);
    sem_close(shm->sems.leaving_end);
    sem_close(shm->sems.cart_arrived);
    sem_close(shm->sems.cart_left);

    for (int i = 0; i < 10; i++) {
        sem_close(shm->sems.cart_order[i]);
    }

    sem_unlink("/xdorosv00_log_mutex");
    sem_unlink("/xdorosv00_boarding_start");
    sem_unlink("/xdorosv00_boarding_end");
    sem_unlink("/xdorosv00_leaving_start");
    sem_unlink("/xdorosv00_leaving_end");
    sem_unlink("/xdorosv00_cart_arrived");
    sem_unlink("/xdorosv00_cart_dest");
    sem_unlink("/xdorosv00_cart_left");

    for (int i = 0; i < 10; i++) {
        char sem_name[50];
        snprintf(sem_name, sizeof(sem_name), "/xdorosv00_cart_order_%d", i);
        sem_unlink(sem_name);
    }

    shm->sems.log_mutex = NULL;
    shm->sems.boarding_start = NULL;
    shm->sems.boarding_end = NULL;
    shm->sems.leaving_start = NULL;
    shm->sems.leaving_end = NULL;
    shm->sems.cart_arrived = NULL;
    shm->sems.cart_left = NULL;

    for (int i = 0; i < 10; i++) {
        shm->sems.cart_order[i] = NULL;
    }

}


/* Function used to clean all memory and semaphores in case of critical fail*/
void global_shutdown(shm_t* shm_ptr) {
    if (shm_ptr == NULL) error("Invalid shared memory pointer for global shutdown");

    // update value due to fork failure
    sem_wait(shm_ptr->sems.log_mutex);
    shm_ptr->ppl_waiting = 0;
    sem_post(shm_ptr->sems.log_mutex);

    for (int i = 0; i < shm_ptr->V; i++) {
        sem_post(shm_ptr->sems.cart_arrived);
        sem_post(shm_ptr->sems.cart_order[i]);
    }

    for (int i = 0; i < shm_ptr->N; i++) {
        sem_post(shm_ptr->sems.boarding_start);
        sem_post(shm_ptr->sems.boarding_end);
        sem_post(shm_ptr->sems.cart_left);
        sem_post(shm_ptr->sems.leaving_start);
        sem_post(shm_ptr->sems.leaving_end);
    }
}


/* inits semaphores */
void semaphore_init(shm_t* shm_data) {
    if (shm_data == NULL) {
        fclose(file);
        error("Invalid shared memory pointer for semaphore init");
    }

    shm_data->sems.log_mutex = NULL;
    shm_data->sems.boarding_start = NULL;
    shm_data->sems.boarding_end = NULL;
    shm_data->sems.leaving_start = NULL;
    shm_data->sems.leaving_end = NULL;
    shm_data->sems.cart_arrived = NULL;
    shm_data->sems.cart_left = NULL;

    shm_data->sems.log_mutex = sem_open("/xdorosv00_log_mutex", O_CREAT | O_EXCL, 0644, 1);
    if (shm_data->sems.log_mutex == SEM_FAILED) {
        perror("sem_open log_mutex");
        fclose(file);
        sems_cleanup(shm_data);
        error("Failed to create log mutex semaphore");
    }

    shm_data->sems.boarding_start = sem_open("/xdorosv00_boarding_start", O_CREAT | O_EXCL, 0644, 0);
    if (shm_data->sems.boarding_start == SEM_FAILED) {
        perror("sem_open boarding_start");
        fclose(file);
        sems_cleanup(shm_data);
        error("Failed to create boarding start semaphore");
    }

    shm_data->sems.boarding_end = sem_open("/xdorosv00_boarding_end", O_CREAT | O_EXCL, 0644, 0);
    if (shm_data->sems.boarding_end == SEM_FAILED) {
        perror("sem_open boarding_end");
        fclose(file);
        sems_cleanup(shm_data);
        error("Failed to create boarding end semaphore");
    }

    shm_data->sems.cart_arrived = sem_open("/xdorosv00_cart_arrived", O_CREAT | O_EXCL, 0644, 0);
    if (shm_data->sems.cart_arrived == SEM_FAILED) {
        perror("sem_open cart_arrived");
        fclose(file);
        sems_cleanup(shm_data);
        error("Failed to create cart arrived semaphore");
    }

    shm_data->sems.leaving_start = sem_open("/xdorosv00_leaving_start", O_CREAT | O_EXCL, 0644, 0);
    if (shm_data->sems.leaving_start == SEM_FAILED) {
        perror("sem_open leaving_start");
        fclose(file);
        sems_cleanup(shm_data);
        error("Failed to create leaving start semaphore");
    }

    shm_data->sems.leaving_end = sem_open("/xdorosv00_leaving_end", O_CREAT | O_EXCL, 0644, 0);
    if (shm_data->sems.leaving_end == SEM_FAILED) {
        perror("sem_open leaving_end");
        fclose(file);
        sems_cleanup(shm_data);
        error("Failed to create leaving end semaphore");
    }

    shm_data->sems.cart_left = sem_open("/xdorosv00_cart_left", O_CREAT | O_EXCL, 0644, 0);
    if (shm_data->sems.cart_left == SEM_FAILED) {
        perror("sem_open cart_left");
        fclose(file);
        sems_cleanup(shm_data);
        error("Failed to create cart left semaphore");
    }

    for (int i = 0; i < 10; i++) {
        char sem_name[50];
        snprintf(sem_name, sizeof(sem_name), "/xdorosv00_cart_order_%d", i);
        int initial_value = (i == 0) ? 1 : 0;
        shm_data->sems.cart_order[i] = sem_open(sem_name, O_CREAT | O_EXCL, 0644, initial_value);
        if (shm_data->sems.cart_order[i] == SEM_FAILED) {
            perror("sem_open cart_order");
            fclose(file);
            sems_cleanup(shm_data);
            error("Failed to create cart order semaphore");
        }
    }
}


/*safely converts str to int
 * @params: s - string to convert
 *          min - minimum allowed value
 *          max - maximum allowed value
 *          result - pointer to store the result, can be NULL if not needed
 * @return: 0 on success, -1 on failure (invalid format or out of range)
 */
int parse_int(const char *s, int min, int max, int *result) {
    char *end = NULL;
    long val = strtol(s, &end, 10);

    // check if empty and for noninteger characters
    if (end == s || *end != '\0') return -1;

    // check range
    if (val < min || val > max) return -1;

    // we can convert because there can't be a number in parameters
    // that can overlfow int32 (specified by the problem)
    *result = (int)val;
    return 0;
}


/* checks command line arguments and parses them to integers
 * @params: argc - argument count
 *          argv - argument vector
 *          pointers to store parsed values (V, N, K, TV, TN, O)
 * @return: 0 on success, exits with error message on failure
 */
int check_params(int argc, char **argv, shm_t *shm_data) {
    if (argc != 7) {
        usage();
        fprintf(stderr, "Wrong number of arguments\n");
        return 1;
    }

    if (parse_int(argv[1], 1, 9, &shm_data->V) == -1 ||
        parse_int(argv[2], 1, 9999, &shm_data->N) == -1 ||
        parse_int(argv[3], 4, 40, &shm_data->K) == -1 ||
        parse_int(argv[4], 0, 1000, &shm_data->TV) == -1 ||
        parse_int(argv[5], 0, 1000, &shm_data->TN) == -1 ||
        parse_int(argv[6], 1, 100, &shm_data->O) == -1)
        {
            usage();
            fprintf(stderr, "Invalid arguments\n");
            return 1;
        }

    return 0;
}


/* cleans up shared memory resources
 * @params: pointer to const shm_data_t containing shared memory info
 * @return: void, exits on failure
 */
void memory_cleanup(const shm_data_t* shm_data) {
    if (shm_data == NULL)
        error("Invalid shared memory structure pointer");

    if (shm_data->shm_data_pointer == NULL)
        error("Invalid shared memory data pointer");

    // Unmap the shared memory
    munmap(shm_data->shm_data_pointer, SHM_SIZE);

    // Unlink the shared memory object
    shm_unlink(SHM_NAME);
    close(shm_data->shm_fd);
}


shm_data_t create_shared_memory(void) {
    // Opening the shared memory
    int shm_fd = shm_open(SHM_NAME, O_RDWR | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);

    // If the shared memory already exists, unlink it and try again
    if (shm_fd == -1) {
        if (errno == EEXIST) {
            if (shm_unlink(SHM_NAME) == -1) {
                error("Cannot unlink existing shared memory");
            }
            shm_fd = shm_open(SHM_NAME, O_RDWR | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
            if (shm_fd == -1) {
                error("Cannot recreate shared memory");
            }
        } else {
            error("Cannot create shared memory");
        }
    }

    // set shared memory size
    if (ftruncate (shm_fd, SHM_SIZE) == -1) {
        close(shm_fd);
        shm_unlink(SHM_NAME);
        error("Cannot set shared memory size");
    }

    // map shared memory
    shm_t *shm = mmap(NULL, SHM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (shm == MAP_FAILED) {
        close(shm_fd);
        shm_unlink(SHM_NAME);
        error("Cannot map shared memory");
    }

    shm_data_t shm_data = {
        .shm_fd = shm_fd,
        .shm_data_pointer = shm
    };
    return shm_data;
}


void print_log(shm_t *shm, const char *fmt, ...) {
    if (sem_wait(shm->sems.log_mutex) == -1) error("[print_log] sem_wait log_mutex failed");

    shm->action_counter++;
    fprintf(file, "%d: ", shm->action_counter);

    va_list args;
    va_start(args, fmt);
    vfprintf(file, fmt, args);
    va_end(args);

    fprintf(file, "\n");
    fflush(file);
    if (sem_post(shm->sems.log_mutex) == -1) error("[print_log] sem_post log_mutex failed");
}


void dispatcher_process(const shm_data_t* shm) {
    shm_t* shm_data = shm->shm_data_pointer;
    semaphores_t sems = shm_data->sems;

    print_log(shm_data, "D: started");

    while (1) {
        sem_wait(sems.log_mutex);

        if (shm_data->ppl_waiting <= 0) {
            sem_post(sems.log_mutex);
            for (int i = 0; i < shm_data->V; i++) {
                sem_post(sems.cart_arrived); //finish all carts processes
            }

            print_log(shm_data, "D: closing");
            break;
        }

        sem_post(sems.log_mutex);
        print_log(shm_data, "D: next cart");

        sem_post(sems.cart_arrived);

        sem_wait(sems.cart_left);

        usleep(shm_data->O);
    }

    _exit(0);
}


void cart_process(shm_t* shm_data, int cart_id) {
    print_log(shm_data, "V %d: started", cart_id);
    semaphores_t sems = shm_data->sems;
    int slots = 0;
    srand(getpid());


    while (1) {
        sem_wait(sems.cart_arrived); // wait for cart to arrive

        sem_wait(sems.log_mutex);
        slots = shm_data->ppl_waiting >= shm_data->K ? shm_data->K : shm_data->ppl_waiting;
        sem_post(sems.log_mutex);

        if (slots <= 0) {
            print_log(shm_data, "V %d: closed", cart_id);
            break;
        }

        print_log(shm_data, "V %d: boarding started", cart_id);

        for (int i = 1; i <= slots; i++) {
            sem_post(sems.boarding_start); // start boarding
            sem_wait(sems.boarding_end); // wait for boarding to confirm
        }

        print_log(shm_data, "V %d: boarding complete", cart_id);

        // get departure_id to maintain order
        sem_wait(sems.log_mutex);
        int departure_id = (shm_data->departure_counter++) % shm_data->V;
        sem_post(sems.log_mutex);

        sem_post(sems.cart_left);

        usleep(shm_data->TV/2 + rand() % (shm_data->TV/2 + 1)); // simulate the ride

        // wait for turn to leave
        sem_wait(sems.cart_order[departure_id]);

        print_log(shm_data, "V %d: leaving started", cart_id);

        for (int i = 1; i <= slots; i++) {
            sem_post(sems.leaving_start); // start leaving
            sem_wait(sems.leaving_end); // wait for leaving to confirm
        }

        print_log(shm_data, "V %d: leaving complete", cart_id);

        // Signal next cart's turn
        int next_id = (departure_id + 1) % shm_data->V;
        sem_post(sems.cart_order[next_id]);
    }

    _exit(0);
}


void passenger_process(shm_t* shm_data, int passenger_id) {
    srand(getpid());
    semaphores_t sems = shm_data->sems;
    print_log(shm_data, "N %d: started", passenger_id);

    usleep(rand() % (shm_data->TN + 1));
    print_log(shm_data, "N %d: queue", passenger_id);

    sem_wait(sems.boarding_start); //alowed
    print_log(shm_data, "N %d: boarding", passenger_id);

    sem_wait(sems.log_mutex);
    shm_data->ppl_waiting--; // left queue and boarded
    sem_post(sems.log_mutex);

    sem_post(sems.boarding_end); // confirm

    sem_wait(sems.leaving_start); // allowed to leave
    print_log(shm_data, "N %d: leaving", passenger_id);
    sem_post(sems.leaving_end); // confirm leave

    _exit(0);
}


int main(int argc, char** argv) {
    shm_data_t shm_st = create_shared_memory();
    shm_t* smd_ptr = shm_st.shm_data_pointer;

    if (check_params(argc, argv, smd_ptr) == 1) {
        memory_cleanup(&shm_st);
        exit(EXIT_FAILURE);
    }

    if ((file = fopen("proj2.out", "w")) == NULL) {
        memory_cleanup(&shm_st);
        error("Error: Opening output file failed.");
    }
    setbuf(file, NULL);


    sems_cleanup(smd_ptr); // clean all existing sems in case of previous run failure
    semaphore_init(smd_ptr);
    smd_ptr->ppl_waiting = smd_ptr->N; // start value of waiting passengers in queue
    smd_ptr->departure_counter = 0;


    pid_t id = fork();
    if (id == 0) {
        dispatcher_process(&shm_st);
    } else if (id < 0) {
        fprintf(stderr, "Failed to create dispatcher process\n");
        fclose(file);
        global_shutdown(smd_ptr);
        while (wait(NULL) > 0 || errno == EINTR)
            ;
        sems_cleanup(smd_ptr);
        memory_cleanup(&shm_st);
        error("Failed to create dispatcher process");
    }

    for (int i = 1; i <= smd_ptr->V; i++)
    {
        int cart_id = i;
        id = fork();

        if (id == 0) {
            cart_process(smd_ptr, cart_id);
        } else if (id < 0) {
            fprintf(stderr, "Failed to create cart process with id %d\n", cart_id);
            fclose(file);
            global_shutdown(smd_ptr);
            while (wait(NULL) > 0 || errno == EINTR)
                ;
            sems_cleanup(smd_ptr);
            memory_cleanup(&shm_st);
            error("Failed to create cart process");
        }
    }

    for (int i = 1; i <= smd_ptr->N; i++) {
        int passenger_id = i;
        id = fork();

        if (id == 0) {
            passenger_process(smd_ptr, passenger_id);
        } else if (id < 0) {
            fprintf(stderr, "Failed to create passenger process with id %d\n", passenger_id);
            fclose(file);
            global_shutdown(smd_ptr);
            while (wait(NULL) > 0 || errno == EINTR)
                ;
            sems_cleanup(smd_ptr);
            memory_cleanup(&shm_st);
            error("Error when creating passenger process.");
        }
    }


    while (wait(NULL) > 0 || errno == EINTR)
        ;
    fclose(file);
    sems_cleanup(smd_ptr);
    memory_cleanup(&shm_st);
    return 0;
}
