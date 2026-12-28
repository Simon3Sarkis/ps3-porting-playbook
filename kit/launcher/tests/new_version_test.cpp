// The answer of the release page (runtime/src/new_version.h): what is understood, what is refused. Without a network. Ends with 1 when something is wrong
#include "../../runtime/src/new_version.h"
#include <cstdio>
#include <string>
using namespace tmx::newer; using std::string; static int bad, all;
#define CHECK(x) (all++, (x) ? (void)0 : (bad++, (void)printf("WRONG line %d: %s\n", __LINE__, #x)))
static const string sum(64, 'a'), repo = "someone/a-game", win = "-Windows-x64.zip";
static string answer(const string& tag, const string& file, const string& digest, const string& from = "https://github.com/someone/a-game/releases/download/v1/", const string& more = "") {
    return "{\"url\":\"x\",\"tag_name\":\"" + tag + "\",\"draft\":false,\"prerelease\":false," + more + "\"assets\":[{\"name\":\"A-Linux-x64.tar.gz\",\"size\":5,\"browser_download_url\":\"" + from + "l\",\"digest\":null},{\"name\":\"" + file + "\",\"size\":90000000,\"digest\":\"" + digest + "\",\"browser_download_url\":\"" + from + file + "\"}],\"body\":\"New:\\r\\n- \\u00fcber \\\"x\\\"\\n\"}"; }
int main() {
    CHECK(compare("1.0.10", "1.0.9") > 0); CHECK(compare("1.0.0", "1.0.0") == 0); CHECK(compare("1.1", "1.0.9") > 0); CHECK(compare("1.0", "1.0.0") == 0); CHECK(compare("0.9.9", "1.0.0") < 0); CHECK(compare("1.0.0 test 1", "1.0.0") == 0); CHECK(compare("2", "10") < 0);
    Release r = read(answer("v1.0.1", "A-v1.0.1-Windows-x64.zip", "sha256:" + sum), repo, win, "1.0.0"); CHECK(r.there && r.newer && r.trouble.empty()); CHECK(r.version == "1.0.1" && r.file == "A-v1.0.1-Windows-x64.zip" && r.bytes == 90000000 && r.sha256 == sum); CHECK(r.notes == "New:\n- \xC3\xBC" "ber \"x\"\n"); CHECK(r.url == "https://github.com/someone/a-game/releases/download/v1/A-v1.0.1-Windows-x64.zip");
    r = read(answer("1.0.0", "A-Windows-x64.zip", "sha256:" + sum), repo, win, "1.0.0"); CHECK(r.there && !r.newer); r = read(answer("v0.9", "A-Windows-x64.zip", "sha256:" + sum), repo, win, "1.0.0"); CHECK(r.there && !r.newer);
    auto refused = [&](const string& j) { const Release x = read(j, repo, win, "1.0.0"); return !x.there && x.trouble == "odd"; };
    CHECK(refused(answer("v1.0.1", "A-Windows-x64.zip", ""))); CHECK(refused(answer("v1.0.1", "A-Windows-x64.zip", "md5:" + sum))); CHECK(refused(answer("v1.0.1", "A-Windows-x64.zip", "sha256:" + sum.substr(1)))); CHECK(refused(answer("v1.0.1", "A-Windows-x64.zip", "sha256:" + string(64, 'g'))));      // no checksum that is one
    CHECK(refused(answer("v1.0.1", "A-Windows-x64.zip", "sha256:" + sum, "https://github.com/another/a-game/releases/download/v1/"))); CHECK(refused(answer("v1.0.1", "A-Windows-x64.zip", "sha256:" + sum, "http://github.com/someone/a-game/releases/download/v1/")));      // from somewhere else
    CHECK(refused(answer("v1.0.1", "..\\\\..\\\\A-Windows-x64.zip", "sha256:" + sum))); CHECK(refused(answer("v1.0.1", "A-MacOS.zip", "sha256:" + sum))); CHECK(refused(answer("nightly", "A-Windows-x64.zip", "sha256:" + sum))); CHECK(refused(answer("v1.0.1/../x", "A-Windows-x64.zip", "sha256:" + sum)));
    string whole = answer("v1.0.1", "A-Windows-x64.zip", "sha256:" + sum); for (size_t n = 0; n < whole.size(); n++) CHECK(refused(whole.substr(0, n)));      // cut off anywhere: nothing
    CHECK(refused("")); CHECK(refused("null")); CHECK(refused("[]")); CHECK(refused("{}")); CHECK(refused(string(5000, '['))); CHECK(refused("{\"tag_name\":\"v1.0.1\",\"assets\":7}")); CHECK(refused("<html>busy</html>"));
    string pre = whole; pre.replace(pre.find("\"prerelease\":false"), 18, "\"prerelease\":true "); CHECK(refused(pre));
    printf("%d of %d checks right\n", all - bad, all); return bad != 0;
}
