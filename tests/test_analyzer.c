#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ciopt/api.h"
#include "../src/ciopt/config.h"
#include "../src/ciopt/parser/ts_parser.h"
#include "../src/ciopt/parser/ast.h"
#include "../src/ciopt/analyzer/complexity_estimator.h"
#include "../src/ciopt/reporting/report.h"
#include "../src/ciopt/reporting/json_reporter.h"
#include "../src/ciopt/reporting/html_reporter.h"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name, expr) do { \
    if (!(expr)) { \
        printf("FAIL: %s\n", name); \
        tests_failed++; \
    } else { \
        printf("PASS: %s\n", name); \
        tests_passed++; \
    } \
} while(0)

static void test_constant_loop(void)
{
    const char *code = 
        "int const_loop(void) {\n"
        "    int sum = 0;\n"
        "    for (int i = 0; i < 10; i++) {\n"
        "        sum += i;\n"
        "    }\n"
        "    return sum;\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_const.c", config);

    TEST("report non-null for constant loop", report != NULL);
    TEST("1 file analyzed", report && report->files_count == 1);
    TEST("1 function analyzed", report && report->files[0]->functions_count == 1);
    
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("constant loop complexity is O(1)", 
             fr->complexity && fr->complexity->estimated_complexity == COMPLEXITY_O_1);
    }

    analysis_report_free(report);
    config_free(config);
}

static void test_linear_loop(void)
{
    const char *code = 
        "int sum_arr(int *arr, int n) {\n"
        "    int sum = 0;\n"
        "    for (int i = 0; i < n; i++) {\n"
        "        sum += arr[i];\n"
        "    }\n"
        "    return sum;\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_linear.c", config);

    TEST("linear loop report non-null", report != NULL);
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("linear loop complexity is O(n)", 
             fr->complexity && fr->complexity->estimated_complexity == COMPLEXITY_O_N);
    }

    analysis_report_free(report);
    config_free(config);
}

static void test_halving_loop(void)
{
    const char *code = 
        "int binary_search_like(int n) {\n"
        "    int count = 0;\n"
        "    while (n > 1) {\n"
        "        n /= 2;\n"
        "        count++;\n"
        "    }\n"
        "    return count;\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_log.c", config);

    TEST("halving loop report non-null", report != NULL);
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("halving loop complexity is O(log n)", 
             fr->complexity && fr->complexity->estimated_complexity == COMPLEXITY_O_LOG_N);
    }

    analysis_report_free(report);
    config_free(config);
}

static void test_nested_loops(void)
{
    const char *code = 
        "void matrix_mult(int n) {\n"
        "    for (int i = 0; i < n; i++) {\n"
        "        for (int j = 0; j < n; j++) {\n"
        "            for (int k = 0; k < n; k++) {\n"
        "                int x = i * j * k;\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_nested.c", config);

    TEST("nested loop report non-null", report != NULL);
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("triple nested loop complexity is O(n^3)", 
             fr->complexity && fr->complexity->estimated_complexity == COMPLEXITY_O_N_CUBED);
    }

    analysis_report_free(report);
    config_free(config);
}

static void test_recursion(void)
{
    const char *code = 
        "int fibonacci(int n) {\n"
        "    if (n <= 1) return n;\n"
        "    return fibonacci(n - 1) + fibonacci(n - 2);\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_fibo.c", config);

    TEST("recursion report non-null", report != NULL);
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("fibonacci complexity is O(2^n)", 
             fr->complexity && fr->complexity->estimated_complexity == COMPLEXITY_O_2_N);
    }

    analysis_report_free(report);
    config_free(config);
}

static void test_anti_patterns(void)
{
    const char *code = 
        "void bad_code(char *str, int n) {\n"
        "    gets(str);\n"
        "    for (int i = 0; i < n; i++) {\n"
        "        strcat(str, \"a\");\n"
        "    }\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    config->detect_anti_patterns = true;
    AnalysisReport *report = ciopt_analyze_source(code, "test_patterns.c", config);

    TEST("anti pattern report non-null", report != NULL);
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("anti-patterns detected", fr->patterns && fr->patterns->count > 0);
    }

    analysis_report_free(report);
    config_free(config);
}

static void test_reporters(void)
{
    const char *code = 
        "int add(int a, int b) { return a + b; }\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_rep.c", config);

    char *json = render_json(report);
    TEST("render_json outputs non-NULL string", json != NULL);
    TEST("render_json contains tool name", json && strstr(json, "CiOpt") != NULL);
    free(json);

    analysis_report_free(report);
    config_free(config);
}

static void test_nlogn_nested_loops(void)
{
    const char *code = 
        "void executeNLogN(int n) {\n"
        "    int operationCount = 0;\n"
        "    for (int i = 0; i < n; i++) {\n"
        "        for (int j = n; j > 0; j = j / 2) {\n"
        "            operationCount++;\n"
        "        }\n"
        "    }\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_nlogn_loops.c", config);

    TEST("nlogn nested loop report non-null", report != NULL);
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("nested loop complexity is O(n log n)", 
             fr->complexity && fr->complexity->estimated_complexity == COMPLEXITY_O_N_LOG_N);
    }

    analysis_report_free(report);
    config_free(config);
}

static void test_nlogn_loop_with_call(void)
{
    const char *code = 
        "void loop_with_bsearch(int *arr, int n, int *queries, int q) {\n"
        "    for (int i = 0; i < q; i++) {\n"
        "        bsearch(&queries[i], arr, n, sizeof(int), NULL);\n"
        "    }\n"
        "}\n";

    AnalysisConfig *config = config_create_default();
    AnalysisReport *report = ciopt_analyze_source(code, "test_nlogn_call.c", config);

    TEST("nlogn loop with call report non-null", report != NULL);
    if (report && report->files_count > 0 && report->files[0]->functions_count > 0) {
        FunctionReport *fr = report->files[0]->functions[0];
        TEST("loop with bsearch complexity is O(n log n)", 
             fr->complexity && fr->complexity->estimated_complexity == COMPLEXITY_O_N_LOG_N);
    }

    analysis_report_free(report);
    config_free(config);
}

/* First node of a type with a name, anywhere below node. */
typedef struct {
    CioptNodeType type;
    const char *name;
    const CioptNode *found;
} NodeSearch;

static void find_visit(CioptNode *node, void *ctx)
{
    NodeSearch *search = (NodeSearch *)ctx;
    const char *name = node->type == CIOPT_NODE_FUNCTION_DEF ? node->data.func_def.name
                     : node->type == CIOPT_NODE_FUNCTION_DECL ? node->data.func_decl.name
                     : node->type == CIOPT_NODE_VARIABLE_DECL ? node->data.var_decl.name
                     : node->type == CIOPT_NODE_CALL ? node->data.call.name
                     : node->type == CIOPT_NODE_IDENTIFIER ? node->data.identifier.name : NULL;
    if (!search->found && node->type == search->type && name && strcmp(name, search->name) == 0)
        search->found = node;
    ciopt_node_visit_children(node, find_visit, ctx);
}

static const CioptNode *find_node(const CioptNode *root, CioptNodeType type, const char *name)
{
    NodeSearch search = { type, name, NULL };
    ciopt_node_visit_children(root, find_visit, &search);
    return search.found;
}

static CioptNode *parse_clean(const char *code)
{
    TsParseInfo info;
    CioptNode *root = ts_parse_c_buffer(code, strlen(code), &info);
    if (info.first_error_line) printf("syntax error in line %d of: %s\n", info.first_error_line, code);
    TEST("no syntax error", root && info.first_error_line == 0);
    return root;
}

/* Expect a function f with these flags. */
static void check_function(const char *code, bool is_isr, bool is_static)
{
    CioptNode *root = parse_clean(code);
    const CioptNode *f = find_node(root, CIOPT_NODE_FUNCTION_DEF, "f");
    TEST(code, f && f->data.func_def.is_isr == is_isr && f->data.func_def.is_static == is_static);
    ciopt_node_free(root);
}

/* Expect a variable x with these flags. */
static void check_variable(const char *code, bool is_volatile, bool is_static)
{
    CioptNode *root = parse_clean(code);
    const CioptNode *x = find_node(root, CIOPT_NODE_VARIABLE_DECL, "x");
    TEST(code, x && x->data.var_decl.is_volatile == is_volatile &&
               x->data.var_decl.is_static == is_static);
    ciopt_node_free(root);
}

/* Is x a single number of a type that can hide no qualifier? */
static void check_plain_number(const char *code, bool is_plain_number)
{
    CioptNode *root = ts_parse_c_buffer(code, strlen(code), NULL);
    const CioptNode *x = find_node(root, CIOPT_NODE_VARIABLE_DECL, "x");
    TEST(code, x && x->data.var_decl.is_plain_number == is_plain_number);
    ciopt_node_free(root);
}

static void test_plain_numbers(void)
{
    check_plain_number("int x;", true);
    check_plain_number("static unsigned long int x = 1;", true);
    check_plain_number("uint8_t y, x;", true);
    check_plain_number("static BaseType_t x = pdFALSE;", true);
    check_plain_number("int *x;", false);
    check_plain_number("int x[3];", false);
    check_plain_number("int (*x)(void);", false);
    check_plain_number("struct s x;", false);
    check_plain_number("my_type x;", false);
    check_plain_number("unsigned my_type x;", false);
    check_plain_number("_Atomic int x;", false);
    check_plain_number("atomic_int x;", false);
}

static void test_function_flags(void)
{
    check_function("void f(void) {}", false, false);
    check_function("static void f(void) {}", false, true);
    check_function("static inline int *f(void) { return 0; }", false, true);
    check_function("__STATIC_INLINE void f(void) {}", false, true);
    check_function("__STATIC_FORCEINLINE\nvoid f(void) {}", false, true);
    check_function("void f(void) { static int x; }", false, false);
    check_function("static int y; void f(void) {}", false, false);

    check_function("ISR(f) {}", true, false);
    check_function("ISR(f, ISR_NOBLOCK) {}", true, false);
    check_function("ISR( f ,\r\n  ISR_NOBLOCK, ISR_NAKED )\r\n{}", true, false);
    check_function("#include <a.h>\nSIGNAL(f) {}", true, false);
    check_function("SIGNAL(f, ISR_BLOCK) {}", true, false);
    check_function("ISR(g) {} void f(void) {}", false, false);

    check_function("void __attribute__((interrupt)) f(void) {}", true, false);
    check_function("static void __attribute__((__interrupt__, no_auto_psv)) f(void) {}", true, true);
    check_function("__attribute__((interrupt(\"IRQ\"))) void f(void) {}", true, false);
    check_function("__attribute__((used))\n__attribute__((interrupt))\nvoid f(void) {}", true, false);
    check_function("void f(void) __attribute__((interrupt)) {}", true, false);
    check_function("void f(void) __attribute__((interrupt(\"IRQ\"))); void f(void) {}", true, false);
    check_function("void f(void), g(void) __attribute__((interrupt)); void f(void) {}", false, false);
    check_function("void f(void) __attribute__((interrupt)), g(void); void f(void) {}", true, false);
    check_function("void __attribute__((section(\"interrupt\"))) f(void) {}", false, false);
    check_function("void __attribute__((section(interrupt))) f(void) {}", false, false);
    check_function("void __attribute__((interrupt)) g(void) {} void f(void) {}", false, false);

    check_function("__irq void f(void) {}", true, false);
    check_function("static __irq void f(void) {}", true, true);
    check_function("void __irq f(void) {}", true, false);
    check_function("__irq void f(void); void f(void) {}", true, false);
    check_function("__interrupt void f(void) {}", true, false);
    check_function("void __interrupt() f(void) {}", true, false);
    check_function("void __interrupt(high_priority) f(void) {}", true, false);
    check_function("void __interrupt(irq(TMR0), base(8)) f(void) {}", true, false);
    check_function("void f(void) { __interrupt(1); __irq(); int __irq = 2; }", false, false);

    check_function("void f(void) __irq { }", true, false);
    check_function("void f(void) __interrupt { }", true, false);
    check_function("static void f(void) __interrupt(1) { }", true, true);
    check_function("void f(int a) IRAM_ATTR __interrupt(1) __irq { }", true, false);
    check_function("void f(void) __irq; void f(void) { }", true, false);
    check_function("void f(void) __interrupt(1); void f(void) { }", true, false);
    check_function("int *f(void) __irq, *g(void); int *f(void) { }", true, false);
    check_function("static ISR(f) {}", true, true);
    check_function("static ISR(f, ISR_NOBLOCK) {}", true, true);
    check_function("ISR(f, ISR_NOBLOCK) IRAM_ATTR {}", true, false);
    check_function("ISR(f) FASTRUN {}", true, false);

    check_function("void IRAM_ATTR f(void) {}", false, false);
    check_function("RTC_IRAM_ATTR static void f(void) {}", false, true);
}

static void test_variable_flags(void)
{
    check_variable("int x;", false, false);
    check_variable("static int x = 1;", false, true);
    check_variable("void g(void) { static volatile int x; }", true, true);
    check_variable("volatile int x;", true, false);
    check_variable("int volatile x = 2;", true, false);
    check_variable("unsigned volatile int x;", true, false);
    check_variable("extern const volatile int x[4];", true, false);
    check_variable("volatile int *x;", false, false);
    check_variable("int *volatile x;", true, false);
    check_variable("int *volatile *x;", false, false);
    check_variable("int **volatile x = 0;", true, false);
    check_variable("int *volatile x[4];", true, false);
    check_variable("volatile int (*x)[4];", false, false);
    check_variable("void (*volatile x)(void);", true, false);
    check_variable("volatile int y, *x;", false, false);
    check_variable("volatile int *y, x;", true, false);
    check_variable("struct { volatile int y; } x;", false, false);
    check_variable("volatile struct { int y; } x;", true, false);

    check_variable("__IO int x;", true, false);
    check_variable("static __I int x = 3;", true, true);
    check_variable("int __O /* why */ x;", true, false);
    check_variable("unsigned __IOM int x;", true, false);
    check_variable("__IM int x[4];", true, false);
    check_variable("__OM int *x;", false, false);
    check_variable("int __IO *x;", false, false);
    check_variable("int * __IO x;", true, false);
    check_variable("int * __IO *x;", false, false);
    check_variable("static char x[4] DMA_ATTR;", false, true);
    check_variable("char x[4] DMA_ATTR = {0};", false, false);
    check_variable("static int x NOINIT_ATTR WORD_ALIGNED_ATTR = 1;", false, true);
    check_variable("__IO int *y, x RTC_DATA_ATTR;", true, false);
    check_variable("void FASTRUN (*x)(void);", false, false);
    check_variable("char DMA_ATTR *x;", false, false);
    check_variable("void (*x)(void) RTC_DATA_ATTR = 0;", false, false);
    check_variable("int * __IO y, *x;", false, false);
    check_variable("struct { __IO int y; } x;", false, false);
    check_variable("int y = (__IO int)3, x;", false, false);
    check_variable("__IO int y; int x;", false, false);
}

static void test_positions(void)
{
    CioptNode *root = parse_clean("/* __IO\r\n */ __IO int a;\r\n"
                                  "ISR(v, A,\r\n B) {\r\n  __ASM volatile (\"nop\"); a = b; }\r\n");
    const CioptNode *f = find_node(root, CIOPT_NODE_FUNCTION_DEF, "v");
    const CioptNode *b = find_node(root, CIOPT_NODE_IDENTIFIER, "b");
    const CioptNode *a = find_node(root, CIOPT_NODE_VARIABLE_DECL, "a");
    TEST("function keeps its lines", f && f->lineno == 3 && f->end_lineno == 5 && f->col_offset == 0);
    TEST("identifier keeps its column", b && b->lineno == 5 && b->col_offset == 30);
    TEST("variable keeps its column", a && a->lineno == 2 && a->col_offset == 13);
    ciopt_node_free(root);
}

/* An identifier that names a function stays one, whatever other scopes say. */
static void test_function_names(void)
{
    CioptNode *root = parse_clean("void g(void) { enum { task = 1 }; }\n"
                                  "#define run 3\n#undef run\n"
                                  "void task(void) {} void run(void) {}\n"
                                  "void h(void) { start(task); start(run); }\n");
    TEST("function name after an enumerator", find_node(root, CIOPT_NODE_IDENTIFIER, "task") != NULL);
    TEST("function name after #undef", find_node(root, CIOPT_NODE_IDENTIFIER, "run") != NULL);
    ciopt_node_free(root);
}

/* Expect a node of a type and name in code that only looks like an annotation. */
static void check_ordinary(const char *code, CioptNodeType type, const char *name)
{
    CioptNode *root = parse_clean(code);
    const CioptNode *node = find_node(root, type, name);
    TEST(code, node && (type != CIOPT_NODE_FUNCTION_DEF || !node->data.func_def.is_isr));
    ciopt_node_free(root);
}

static void test_ordinary_names(void)
{
    check_ordinary("int *ISR(x) { return 0; }", CIOPT_NODE_FUNCTION_DEF, "ISR");
    check_ordinary("static void FASTRUN(void) { }", CIOPT_NODE_FUNCTION_DEF, "FASTRUN");
    check_ordinary("static int __ramfunc(int n) { return n; }", CIOPT_NODE_FUNCTION_DEF, "__ramfunc");
    check_ordinary("static int FASTRUN;", CIOPT_NODE_VARIABLE_DECL, "FASTRUN");
    check_ordinary("static uint8_t FASTRUN = 1;", CIOPT_NODE_VARIABLE_DECL, "FASTRUN");
    check_ordinary("struct mode FASTRUN;", CIOPT_NODE_VARIABLE_DECL, "FASTRUN");
    check_ordinary("int f(int FASTRUN) { return (char)FASTRUN; }", CIOPT_NODE_IDENTIFIER, "FASTRUN");
    check_ordinary("int f(void) { return FASTRUN * g(3); }", CIOPT_NODE_IDENTIFIER, "FASTRUN");
    check_ordinary("int f(void) { return x == FASTRUN * 2; }", CIOPT_NODE_IDENTIFIER, "FASTRUN");
    check_ordinary("void f(void) { if (x) y = (int)FASTRUN; }", CIOPT_NODE_IDENTIFIER, "FASTRUN");
    check_ordinary("int f(int __irq) { return __irq * g(3); }", CIOPT_NODE_IDENTIFIER, "__irq");
    check_ordinary("void f(void) { if (x) y = (int)__irq; }", CIOPT_NODE_IDENTIFIER, "__irq");
}

static bool calls_interrupt(const char *statement)
{
    char code[128];
    snprintf(code, sizeof(code), "int f(int n) { %s }", statement);
    CioptNode *root = parse_clean(code);
    NodeSearch search = { CIOPT_NODE_CALL, "__interrupt", NULL };
    ciopt_node_visit_children(root, find_visit, &search);
    ciopt_node_free(root);
    return search.found != NULL;
}

static void test_ordinary_calls(void)
{
    TEST("call in a product", calls_interrupt("return __interrupt(n) * abs(1);"));
    TEST("call after if", calls_interrupt("if (n) __interrupt(1);"));
    TEST("call after else if", calls_interrupt("if (n) n++; else if (n > 1) __interrupt(1);"));
    TEST("call after while", calls_interrupt("while (n--) __interrupt(n);"));
    TEST("call after for", calls_interrupt("for (int i = 0; i < n; i++) __interrupt(n);"));
    TEST("call after a cast", calls_interrupt("if (n) (void)__interrupt(1);"));
    TEST("returned after a cast", calls_interrupt("if (n) n++; else return (int)__interrupt(1);"));
}

static void check_noreturn(const char *code, bool expected)
{
    CioptNode *root = parse_clean(code);
    const CioptNode *def = find_node(root, CIOPT_NODE_FUNCTION_DEF, "f");
    const CioptNode *decl = find_node(root, CIOPT_NODE_FUNCTION_DECL, "f");
    TEST(code, (def || decl) && (!def || def->data.func_def.is_noreturn == expected) &&
               (!decl || decl->data.func_decl.is_noreturn == expected));
    ciopt_node_free(root);
}

static void test_noreturn(void)
{
    check_noreturn("void f(void) {}", false);
    check_noreturn("void f(void);", false);
    check_noreturn("_Noreturn void f(void) {}", true);
    check_noreturn("static _Noreturn void f(void);", true);
    check_noreturn("noreturn void f(void) {}", true);
    check_noreturn("[[noreturn]] void f(void) {}", true);
    check_noreturn("[[noreturn]] static void f(void);", true);
    check_noreturn("[[deprecated]] void f(void);", false);
    check_noreturn("__attribute__((noreturn)) void f(void) {}", true);
    check_noreturn("void __attribute__((used, __noreturn__)) f(void) {}", true);
    check_noreturn("void f(void) __attribute__((noreturn));", true);
    check_noreturn("void f(void) __attribute__((noreturn)); void f(void) {}", true);
    check_noreturn("void f(void), g(void) __attribute__((noreturn)); void f(void) {}", false);
    check_noreturn("__NO_RETURN void f(void) {}", true);
    check_noreturn("void __NO_RETURN f(void);", true);
    check_noreturn("__NO_RETURN static void f(void); static void f(void) {}", true);
    check_noreturn("void f(void) __NO_RETURN;", true);
    check_noreturn("__declspec(noreturn) void f(void) {}", true);
    check_noreturn("__attribute__((noreturn)) void g(void); void f(void) {}", false);
    check_function("void __attribute__((interrupt, noreturn)) f(void) {}", true, false);
}

/* Expect the argument of g(...) to be a number that is exact or stands in. */
static void check_argument(const char *code, bool exact, long long value)
{
    CioptNode *root = parse_clean(code);
    const CioptNode *g = find_node(root, CIOPT_NODE_CALL, "g");
    const CioptNode *arg = g && g->data.call.args.count ? g->data.call.args.nodes[0] : NULL;
    while (arg && arg->type == CIOPT_NODE_CAST) arg = arg->data.cast.expr;
    TEST(code, arg && arg->type == CIOPT_NODE_INT_LITERAL &&
               arg->data.int_literal.is_exact == exact && arg->data.int_literal.value == value);
    ciopt_node_free(root);
}

static void test_exact_values(void)
{
    check_argument("void f(void) { g(7); }", true, 7);
    check_argument("void f(void) { g(0x10UL); }", true, 16);
    check_argument("void f(void) { g(false); }", true, 0);
    check_argument("#define WAIT 0\nvoid f(void) { g(WAIT); }", true, 0);
    check_argument("#define WAIT (0U)\nvoid f(void) { g((int)WAIT); }", true, 0);
    check_argument("#define WAIT 0xffffffffUL /* ever */\nvoid f(void) { g(WAIT); }", true, 0xffffffffLL);
    check_argument("#define WAIT (2 * 5)\nvoid f(void) { g(WAIT); }", false, 2);
    check_argument("#define WAIT 99999999999999999999\nvoid f(void) { g(WAIT); }", false, LLONG_MAX);
    check_argument("#if A\n#define WAIT 3\n#else\n#define WAIT 0\n#endif\nvoid f(void) { g(WAIT); }", false, 0);
    check_argument("#define WAIT 4\n#define WAIT 4\nvoid f(void) { g(WAIT); }", true, 4);
    check_argument("void f(void) { g(WAIT); }\n#define WAIT 4\n", false, 4);
    check_argument("enum { A = 0 }; void f(void) { g(A); }", true, 0);
    check_argument("enum { A = (-1) }; void f(void) { g((A)); }", true, -1);
    check_argument("enum { A, B, C = 7, D }; void f(void) { g(B); }", true, 1);
    check_argument("enum { A, B, C = 7, /* c */ D }; void f(void) { g(D); }", true, 8);
    check_argument("enum { A = 1 << 3, B }; void f(void) { g(A); }", false, 2);
    check_argument("enum { A = 1 << 3, B }; void f(void) { g(B); }", false, 2);
    check_argument("enum { A,\n#ifdef X\nX1,\n#endif\nB }; void f(void) { g(B); }", false, 2);
    check_argument("void f(void) { enum { A = 9 }; g(A); }", true, 9);
}

static void check_macro(const char *code, const char *name, const char *body, int lineno)
{
    CioptNode *root = ts_parse_c_buffer(code, strlen(code), NULL);
    const CioptMacro *macro = ciopt_find_macro(root, name);
    TEST(code, body ? macro && strcmp(macro->body, body) == 0 && macro->lineno == lineno : !macro);
    ciopt_node_free(root);
}

static void test_macros(void)
{
    check_macro("int a;\n#define LOCK() enter(1)\n", "LOCK", "enter(1)", 2);
    check_macro("#define LOCK() enter()", "LOCKS", NULL, 0);
    check_macro("#define LOCK() enter()", "LOC", NULL, 0);
    check_macro("/*\r\n*/ # define M(a, b) do { a; \\\r\n  b /* c\r\n d */; } while (0) // e\r\nint x;",
                "M", "do { a;   b  ; } while (0)", 2);
    check_macro("#define M(a, \\\n b) a\\\nb\n", "M", "ab", 1);
    check_macro("#define M(s) p(\"// /* \\\"\", ')', s)", "M", "p(\"// /* \\\"\", ')', s)", 1);
    check_macro("#define M(x) one\n#undef M\n\n#define M(x) two\n", "M", "two", 4);
    check_macro("#define M(...)\n", "M", "", 1);
    check_macro("#define M (x) + 1\n", "M", "(x) + 1", 1);
    check_macro("#define printf my_printf // c\n", "printf", "my_printf", 1);
    check_macro("#define UNLOCK taskEXIT_CRITICAL", "UNLOCK", "taskEXIT_CRITICAL", 1);
    check_macro("#define UNLOCK exit_critical (&mux, f(2))", "UNLOCK", "exit_critical (&mux, f(2))", 1);
    check_macro("#define N 5\n", "N", "5", 1);
    check_macro("#define N f(1) + g(2)\n", "N", "f(1) + g(2)", 1);
    check_macro("#define N\n", "N", "", 1);
    check_macro("#if 0\n#define N 1\n#endif\n", "N", NULL, 0);
    check_macro("#if 0\n#ifdef A\n#else\n#define N 1\n#endif\n#else\n#define N 2\n#endif\n", "N", "2", 7);
    check_macro("#if 01\n#define N 1\n#endif\n", "N", "1", 2);
    check_macro("// #define M() x\nchar *s = \"\\\n#define M() x\";\n", "M", NULL, 0);
    TEST("no macro without a tree", ciopt_find_macro(NULL, "M") == NULL);
}

/* Input that ends in the middle of something. The buffer has no terminator, so
 * the sanitizers see any read past its end. */
static void test_unfinished_input(void)
{
    static const char *const cases[] = {
        "", "/", "/*", "/* *", "//", "// \\", "\"", "\"\\", "'", "'\\", "\\", "\\\r", "#", "#define A \\",
        "#define A \\\r", "__IO", "__irq", "__irq void f", "__interrupt(", "__interrupt()",
        "ISR", "ISR(", "ISR(a", "ISR(a,", "ISR(a, b", "ISR(a, b)", "ISR(a, b) {", "ISR(a) __irq", "void f() __irq", "int x FASTRUN", "__attribute__",
        "__attribute__((", "__attribute__((interrupt", "__attribute__((interrupt))", "__ASM", "1'",
        "#define", "#define M", "#define M(", "#define M(a", "#define M() \"", "#define M f(", "#undef", "#undef \n", "enum { a", "void f(int a", "void f() __attribute__((interrupt)",
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        size_t length = strlen(cases[i]);
        char *buffer = (char *)malloc(length ? length : 1);
        if (!buffer) continue;
        memcpy(buffer, cases[i], length);
        CioptNode *root = ts_parse_c_buffer(buffer, length, NULL);
        TEST("unfinished input is parsed", root != NULL);
        ciopt_node_free(root);
        free(buffer);
    }
}

int main(void)
{
    printf("=== Running CiOpt Comprehensive Analyzer Tests ===\n\n");

    test_constant_loop();
    test_linear_loop();
    test_halving_loop();
    test_nested_loops();
    test_recursion();
    test_anti_patterns();
    test_reporters();
    test_nlogn_nested_loops();
    test_nlogn_loop_with_call();
    test_plain_numbers();
    test_function_flags();
    test_variable_flags();
    test_positions();
    test_function_names();
    test_ordinary_names();
    test_ordinary_calls();
    test_noreturn();
    test_exact_values();
    test_macros();
    test_unfinished_input();

    printf("\n=== Summary: %d passed, %d failed ===\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}