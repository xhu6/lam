import std;

import lam.cli.compile;
import lam.cli.eval;

int main(int argc, char **argv) {
  if (argc >= 2 && std::string_view(argv[1]) == "compile")
    return lam::cli::compile_main(argc, argv);

  return lam::cli::eval_main(argc, argv);
}
