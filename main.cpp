#include "shared.hpp"
#include <memory>
#include <string>

int main() {
  std::unique_ptr<UIManager> ui = std::make_unique<UIManager>();
  std::string query = ui->getQueryString();
  return 0;
}
