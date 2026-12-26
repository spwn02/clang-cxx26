#include <sql.h>
#include <string>
namespace shop { struct users { std::string name; int age; std::string email; }; struct orders { int id; std::string user; double total; }; }
auto qualified = sql!<^^shop>(SELECT users.name FROM users);
