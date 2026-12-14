#include <json.h>
#include <string>

std::string cert_path = "/etc/c.pem";

auto cfg = json!({ "port": 8080, "hosts": ["alpha", "beta"], "tls": { "enabled": true, "cert": cert_path }, "content-type": "text/html" });
void pending() { auto v = json!({"n": cert_pa}); }
auto dup = json!({"a": 1, "a": 2});
void use() { cfg.; }
#define ID(x) (x)
auto wrapped = ID(json!({"w": 1}));
auto neg = json!({"n": -5});
auto spaced = json!({"n": - 7});
