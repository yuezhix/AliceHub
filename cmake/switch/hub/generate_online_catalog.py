"""Generate the offline Switch index from Android's downloadable entries."""
import json
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET


# Chinese names for titles that values-zh leaves in Latin script. Used only by
# the desktop Hub (Android keeps its own strings).
ZH_OVERRIDES = {
    "HUSHABY BABY": "摇篮曲 HUSHABY BABY",
    "Dr.STOP!": "时间停止 Dr.STOP!",
    "DALK": "达尔克 DALK",
    "Only You -Re Cross-": "Only You 世纪末的朱丽叶们 -Re Cross-",
    "AliveZ": "生还者 AliveZ",
    "DUNGEONS & DOLLS": "地下城与人偶 DUNGEONS & DOLLS",
    "D.P.S. Ver_N": "D.P.S. 梦幻程序系统 Ver_N",
    "Girls": "少女们 Girls",
    "DEBUT": "出道 DEBUT",
    "self": "自我 self",
    "D.P.S. SG set3 - Rabbit P4P": "D.P.S. SG set3 兔子 P4P",
}


def zh_title(english, chinese):
    return ZH_OVERRIDES.get(english, chinese)


def generate(root):
    src = root / "project/app/src/main"
    kotlin = src / "java/io/github/kichikuou/xsystem4"
    catalog = (kotlin / "GameCatalog.kt").read_text(encoding="utf-8")
    installer = (kotlin / "OnlineInstaller.kt").read_text(encoding="utf-8")
    def load(path):
        return {element.attrib["name"]: "".join(element.itertext())
                for element in ET.parse(path).getroot() if element.tag == "string"}
    strings = load(src / "res/values/strings.xml")
    strings_zh = load(src / "res/values-zh/strings.xml")
    strings_ja = load(src / "res/values-ja/strings.xml")
    urls = dict(re.findall(r'const val (\w+) = "https://alicehub\.000\.moe/([a-z0-9_-]+)"',
                           installer))
    descriptors = {}
    for key, body in re.findall(r"(ID_\w+) -> GameDescriptor\((.*?)\n {12}\)", catalog, re.S):
        if "supportsOnlineBaseInstall = true" not in body:
            continue
        title = re.search(r"title = stringResolver\(R.string\.(\w+)\)", body)[1]
        url = re.search(r"onlineBaseCdnUrl = OnlineInstaller\.(\w+)", body)[1]
        english = strings[title].replace(r"\'", "'")
        japanese = strings_ja.get(title, strings[title]).replace(r"\'", "'")
        descriptors[key] = (urls[url], english,
                            zh_title(english, strings_zh.get(title, strings[title]).replace(r"\'", "'")),
                            japanese)

    order = catalog.split("private val BUILT_IN_SELECT_ORDER: List<String> = listOf(", 1)[1]
    order = re.findall(r"ID_\w+", order.split(")", 1)[0])
    assert descriptors and set(descriptors) <= set(order)
    games = [descriptors[key] for key in order if key in descriptors]
    assert len({game[0] for game in games}) == len(games)
    quote = lambda s: json.dumps(s, ensure_ascii=False)
    rows = [f"    {{{quote(slug)}, {quote(title)}, {quote(title_zh)}, {quote(title_ja)}}},"
            for slug, title, title_zh, title_ja in games]
    return "static const OnlineGame online_games[] = {\n" + "\n".join(rows) + "\n};\n"


def generate_titles(root):
    """Chinese titles for every catalog game, matched to library folders by
    their default folder name or launcher .ain (desktop Hub only)."""
    src = root / "project/app/src/main"
    catalog = (src / "java/io/github/kichikuou/xsystem4/GameCatalog.kt").read_text(encoding="utf-8")
    def load(path):
        return {element.attrib["name"]: "".join(element.itertext())
                for element in ET.parse(path).getroot() if element.tag == "string"}
    strings_zh = load(src / "res/values-zh/strings.xml")
    quote = lambda s: json.dumps(s, ensure_ascii=False)
    rows = []
    for key, body in re.findall(r"(ID_\w+) -> GameDescriptor\((.*?)\n {12}\)", catalog, re.S):
        title = re.search(r"title = stringResolver\(R.string\.(\w+)\)", body)
        folder = re.search(r'defaultDirName = "([^"]+)"', body)
        ain = re.search(r'expectedAinName = "([^"]+)"', body)
        if not title or not folder or title[1] not in strings_zh:
            continue
        english = re.sub(r"\\'", "'", load(src / "res/values/strings.xml").get(title[1], ""))
        zh = zh_title(english, strings_zh[title[1]].replace(r"\'", "'"))
        rows.append(f"    {{{quote(folder[1])}, {quote(ain[1]) if ain else 'NULL'}, {quote(zh)}}},")
    assert rows
    return "static const GameTitle game_titles[] = {\n" + "\n".join(rows) + "\n};\n"


if __name__ == "__main__":
    Path(sys.argv[2]).write_text(generate(Path(sys.argv[1])), encoding="utf-8")
    if len(sys.argv) > 3:
        Path(sys.argv[3]).write_text(generate_titles(Path(sys.argv[1])), encoding="utf-8")
