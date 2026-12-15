import std;

import lam.test;

void tokenizer_tests(lam::test::Suite &suite);
void parser_tests(lam::test::Suite &suite);
void analysis_tests(lam::test::Suite &suite);
void krivine_tests(lam::test::Suite &suite);
void printer_tests(lam::test::Suite &suite);
void backend_tests(lam::test::Suite &suite);

int main(int argc, char **argv) {
  std::string_view selected_suite;

  if (argc == 3 && std::string_view{argv[1]} == "--suite") {
    selected_suite = argv[2];
  } else if (argc != 1) {
    std::println(std::cerr, "Usage: {} [--suite <name>]", argc > 0 ? argv[0] : "lam_tests");
    std::println(std::cerr, "Suites: tokenizer, parser, analysis, krivine, printer, backend");
    return 2;
  }

  struct SuiteEntry {
    std::string_view name;
    void (*run)(lam::test::Suite &);
  };

  const std::array suites{
    SuiteEntry{"tokenizer", tokenizer_tests},
    SuiteEntry{"parser", parser_tests},
    SuiteEntry{"analysis", analysis_tests},
    SuiteEntry{"krivine", krivine_tests},
    SuiteEntry{"printer", printer_tests},
    SuiteEntry{"backend", backend_tests},
  };

  lam::test::Suite suite;

  if (selected_suite.empty()) {
    for (const auto &entry : suites)
      entry.run(suite);
  } else {
    const auto it = std::ranges::find_if(suites, [&](const SuiteEntry &entry) { return entry.name == selected_suite; });
    if (it == suites.end()) {
      std::println(std::cerr, "Unknown test suite '{}'", selected_suite);
      std::println(std::cerr, "Suites: tokenizer, parser, analysis, krivine, printer, backend");
      return 2;
    }

    it->run(suite);
  }

  return suite.finish();
}
