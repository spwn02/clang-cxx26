#include <html.h>
#include <string>
std::string name = "Ann";
auto page = html!(<ul class="items" data-count="2"><li>{ name }</li><br/></ul>);
auto mismatch = html!(<ul></ol>);
auto after_lt = html!(<);
auto in_tag = html!(<a );
auto with_prefix = html!(<a h);
auto half = html!(<ul><li );
auto closing = html!(<ul></);
auto in_hole = html!(<p>{ na }</p>);
#define ID(x) (x)
auto wrapped = ID(html!(<p class="w">"x"</p>));
auto broken_hole = html!(<ul>{ name }</ol>);
auto good_and_bad = html!(<ul>{ name }{ zz_missing }</ol>);
auto labelled = html!(<label for="n">"Name"</label>);
auto retag = html!(<d class="a">"x"</d>);
auto nested = html!(<div><div>"x"</div></div>);
auto outer = html!(<div><p>"x"</div>);
