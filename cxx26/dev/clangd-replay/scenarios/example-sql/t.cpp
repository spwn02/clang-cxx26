#include <sql.h>
#include <string>
namespace shop { struct users { std::string name; int age; std::string email; }; struct orders { int id; std::string user; double total; }; }
int min_age = 18;
auto q = sql!<^^shop>(SELECT u.name, u.age FROM users AS u WHERE u.age > {min_age} AND u.name <> "root");
auto bad = sql!<^^shop>(SELECT agee FROM users);
auto in_select = sql!<^^shop>(SELECT  FROM users);
auto in_table = sql!<^^shop>(SELECT name FROM );
auto after_from = sql!<^^shop>(SELECT name FROM users );
auto in_alias = sql!<^^shop>(SELECT u. FROM users AS u);
auto in_param = sql!<^^shop>(SELECT name FROM users WHERE age > {min_a});
#define ID(x) (x)
auto wrapped = ID(sql!<^^shop>(SELECT email FROM users));
auto typed = sql!<^^shop>(SELECT name FROM users WHERE age = "x");
auto broken_alias = sql!<^^shop>(SELECT u.email FROM users AS u WHERE u.name = AND u.name = "x");
