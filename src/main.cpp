// sentinel-gui - minimal ncurses GUI for Sentinel PoC
#include <ncurses.h>
#include <vector>
#include <string>
#include <sstream>
#include <iostream>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <array>
#include <sys/wait.h>
#include <unistd.h>
#include <filesystem>
#include <map>
#include <fstream>
#include <ctime>

struct Disk {
    std::string name;   // e.g., sda, nvme0n1, loop0
    std::string node;   // /dev/sda
    std::string model;
    std::string serial;
    std::string size;
    std::string rota;   // "0" or "1" or ""
};

std::string run_cmd_capture(const std::string &cmd) {
    std::array<char, 4096> buf;
    std::string out;
    FILE* fp = popen(cmd.c_str(), "r");
    if(!fp) return out;
    while(fgets(buf.data(), (int)buf.size(), fp)) out += buf.data();
    pclose(fp);
    return out;
}

static inline void trim_quotes(std::string &s) {
    if(s.size()>=2 && s.front()=='\"' && s.back()=='\"') s = s.substr(1, s.size()-2);
}

std::vector<Disk> probe_disks(bool include_loops=false) {
    std::vector<Disk> disks;
    std::string out = run_cmd_capture("lsblk -P -b -o NAME,TYPE,SIZE,MODEL,SERIAL,ROTA 2>/dev/null");
    std::istringstream iss(out);
    std::string line;
    while(std::getline(iss, line)) {
        std::istringstream ls(line);
        std::string token;
        std::map<std::string,std::string> m;
        while(ls >> token) {
            auto eq = token.find('=');
            if(eq==std::string::npos) continue;
            std::string k = token.substr(0,eq);
            std::string v = token.substr(eq+1);
            if(v.size() && v.front()=='\"' && v.back()!='"') {
                std::string rest;
                while(ls >> rest) {
                    v += " " + rest;
                    if(!rest.empty() && rest.back()=='\"') break;
                }
            }
            trim_quotes(v);
            m[k]=v;
        }
        if(m["TYPE"]=="disk") {
            if(!include_loops && m["NAME"].rfind("loop",0)==0) continue;
            Disk d;
            d.name = m["NAME"];
            d.node = "/dev/" + d.name;
            d.model = m["MODEL"];
            d.serial = m["SERIAL"];
            d.size = m["SIZE"];
            d.rota = m["ROTA"];
            disks.push_back(d);
        }
    }
    return disks;
}

std::vector<std::string> list_partitions(const std::string& dev) {
    std::vector<std::string> outv;
    std::string cmd = "lsblk -o NAME,SIZE,TYPE,MOUNTPOINT -r " + dev + " 2>/dev/null | sed 1d";
    std::string out = run_cmd_capture(cmd);
    std::istringstream iss(out);
    std::string line;
    while(std::getline(iss, line)) {
        std::string s;
        std::istringstream ls(line);
        std::string name, size, type;
        ls >> name >> size >> type;
        std::string mp;
        std::getline(ls, mp);
        while(!mp.empty() && (mp.front()==' '||mp.front()=='\t')) mp.erase(0,1);
        s = name + " " + size + " " + type + (mp.size()?(" -> " + mp):"");
        outv.push_back(s);
    }
    return outv;
}

int run_system(const std::string &cmd) {
    int rc = system(cmd.c_str());
    if(rc==-1) return -1;
    if(WIFEXITED(rc)) return WEXITSTATUS(rc);
    return -1;
}

void draw_header(WINDOW* w) {
    werase(w);
    mvwprintw(w,0,1,"SentinelWipe - PoC (arrow keys, Enter)  ");
    mvwprintw(w,1,1,"Select device. Confirm by typing device serial to proceed with destructive action.");
    box(w,0,0);
    wrefresh(w);
}

int main(int argc, char**argv) {
    bool demo_include_loops = false;
    for(int i=1;i<argc;i++) if(std::string(argv[i])=="--demo") demo_include_loops=true;

    initscr();
    noecho();
    cbreak();
    keypad(stdscr, TRUE);
    curs_set(0);

    int h,w; getmaxyx(stdscr,h,w);
    WINDOW* header = newwin(3, w-2, 0, 1);
    WINDOW* listw = newwin(h-6, w/2 - 2, 3, 1);
    WINDOW* detail = newwin(h-6, w/2 - 2, 3, w/2 + 1);
    WINDOW* footer = newwin(3, w-2, h-3, 1);

    std::vector<Disk> disks = probe_disks(demo_include_loops);
    int idx=0;

    while(true) {
        draw_header(header);

        // list window
        werase(listw);
        box(listw,0,0);
        mvwprintw(listw,0,2," Devices ");
        int y=1;
        for(size_t i=0;i<disks.size();i++) {
            if((int)i==idx) wattron(listw, A_REVERSE);
            mvwprintw(listw,y,1,"%s  (%s)", disks[i].node.c_str(), disks[i].model.c_str());
            if((int)i==idx) wattroff(listw, A_REVERSE);
            y++;
            if(y>getmaxy(listw)-2) break;
        }
        wrefresh(listw);

        // detail pane
        werase(detail);
        box(detail,0,0);
        mvwprintw(detail,0,2," Details ");
        if(!disks.empty()) {
            Disk &d = disks[idx];
            mvwprintw(detail,1,1,"Node:  %s", d.node.c_str());
            mvwprintw(detail,2,1,"Model: %s", d.model.c_str());
            mvwprintw(detail,3,1,"Serial:%s", d.serial.c_str());
            std::string type = "Unknown";
            if(d.name.rfind("nvme",0)==0) type="NVMe";
            else if(d.rota=="0") type="SSD";
            else if(d.rota=="1") type="HDD";
            mvwprintw(detail,4,1,"Type:  %s", type.c_str());
            mvwprintw(detail,5,1,"Size:  %s bytes", d.size.c_str());
            auto parts = list_partitions(d.node);
            mvwprintw(detail,7,1,"Partitions:");
            int py = 8;
            for(auto &p: parts) {
                mvwprintw(detail,py++,1,"%s", p.c_str());
                if(py > getmaxy(detail)-2) break;
            }
            mvwprintw(detail, getmaxy(detail)-2, 1, "Press Enter to pick wipe methods. q to quit.");
        }
        wrefresh(detail);

        // footer
        werase(footer);
        box(footer,0,0);
        mvwprintw(footer,1,1,"Use arrows to move. Enter selects. r to refresh. q quits.");
        wrefresh(footer);

        int ch = wgetch(stdscr);
        if(ch==KEY_DOWN) {
            if(idx+1 < (int)disks.size()) idx++;
        } else if(ch==KEY_UP) {
            if(idx>0) idx--;
        } else if(ch==10 || ch==KEY_ENTER) {
            if(disks.empty()) continue;
            Disk &d = disks[idx];
            const char* methods[] = {
                "overwrite-random (dd)",
                "overwrite-zero (dd)",
                "nvme-format (nvme-cli)",
                "ata-secure-erase (hdparm)",
                "cancel"
            };
            int mcount = 5;
            int msel = 0;
            bool have_nvme = (system("which nvme >/dev/null 2>&1")==0) && (d.name.rfind("nvme",0)==0);
            bool have_hdparm = (system("which hdparm >/dev/null 2>&1")==0) && (d.rota!="");
            while(true) {
                werase(detail);
                box(detail,0,0);
                mvwprintw(detail,0,2," Choose wipe method ");
                int my=1;
                for(int i=0;i<mcount;i++) {
                    bool disabled = false;
                    if(i==2 && !have_nvme) disabled = true;
                    if(i==3 && !have_hdparm) disabled = true;
                    if(i==msel) wattron(detail, A_REVERSE);
                    if(disabled) wattron(detail, A_DIM);
                    mvwprintw(detail,my++,1,"%s", methods[i]);
                    if(disabled) wattroff(detail, A_DIM);
                    if(i==msel) wattroff(detail, A_REVERSE);
                }
                mvwprintw(detail,getmaxy(detail)-2,1,"Confirm by typing serial: %s", d.serial.c_str());
                wrefresh(detail);
                int c = wgetch(detail);
                if(c==KEY_DOWN) { if(msel+1<mcount) msel++; }
                else if(c==KEY_UP) { if(msel>0) msel--; }
                else if(c==10 || c==KEY_ENTER) {
                    if(msel==4) break;
                    if((msel==2 && !have_nvme) || (msel==3 && !have_hdparm)) { beep(); continue; }
                    echo();
                    curs_set(1);
                    werase(footer); box(footer,0,0);
                    mvwprintw(footer,1,1,"Type device serial EXACTLY to confirm wipe: ");
                    wrefresh(footer);
                    char buf[256]; wgetnstr(footer, buf, sizeof(buf)-1);
                    noecho(); curs_set(0);
                    std::string typed(buf);
                    if(typed != d.serial) {
                        werase(footer); box(footer,0,0);
                        mvwprintw(footer,1,1,"Serial mismatch. aborted. Press any key.");
                        wrefresh(footer);
                        wgetch(footer);
                        break;
                    }
                    std::string method;
                    std::string cmd;
                    if(msel==0) {
                        method="overwrite-random";
                        cmd = "bash scripts/wipe-device.sh " + d.node + " overwrite-random";
                    } else if(msel==1) {
                        method="overwrite-zero";
                        cmd = "bash scripts/wipe-device.sh " + d.node + " overwrite-zero";
                    } else if(msel==2) {
                        method="nvme-format";
                        cmd = "bash scripts/wipe-device.sh " + d.node + " nvme-format";
                    } else if(msel==3) {
                        method="ata-secure-erase";
                        cmd = "bash scripts/wipe-device.sh " + d.node + " ata-secure-erase";
                    }
                    werase(detail); box(detail,0,0);
                    mvwprintw(detail,1,1,"Wiping %s using %s ... see /tmp/sentinel-wipe-*.log", d.node.c_str(), method.c_str());
                    mvwprintw(detail,3,1,"Command: %s", cmd.c_str());
                    mvwprintw(detail,5,1,"Press 'c' to cancel (best-effort).");
                    wrefresh(detail);

                    int rc = run_system(cmd);
                    // read post-wipe sample
                    std::string post_hash_cmd = "dd if=" + d.node + " bs=1M count=1 status=none | sha256sum | awk '{print $1}'";
                    std::string sample_hash = run_cmd_capture(post_hash_cmd);
                    while(!sample_hash.empty() && (sample_hash.back()=='\n' || sample_hash.back()=='\r')) sample_hash.pop_back();

                    std::filesystem::create_directory("attestations");
                    std::string attfile = "attestations/attest-" + d.name + "-" + std::to_string(time(NULL)) + ".json";
                    std::ostringstream js;
                    js << "{\\n";
                    js << "  \\\"device_node\\\":\\\"" << d.node << "\\\",\\n";
                    js << "  \\\"model\\\":\\\"" << d.model << "\\\",\\n";
                    js << "  \\\"serial\\\":\\\"" << d.serial << "\\\",\\n";
                    js << "  \\\"wipe_method\\\":\\\"" << method << "\\\",\\n";
                    js << "  \\\"post_wipe_sample_sha256\\\":\\\"" << sample_hash << "\\\",\\n";
                    js << "  \\\"timestamp\\\":\\\"" << std::to_string(time(NULL)) << "\\\"\\n";
                    js << "}\\n";
                    std::ofstream ofs(attfile);
                    ofs << js.str();
                    ofs.close();
                    if(!std::filesystem::exists("keys/commander_key.pem")) {
                        run_system("mkdir -p keys && openssl genpkey -algorithm RSA -out keys/commander_key.pem -pkeyopt rsa_keygen_bits:2048");
                        run_system("openssl rsa -in keys/commander_key.pem -pubout -out keys/commander_pub.pem");
                    }
                    std::string sigcmd = "openssl dgst -sha256 -sign keys/commander_key.pem -out " + attfile + ".sig " + attfile;
                    run_system(sigcmd);

                    werase(footer); box(footer,0,0);
                    mvwprintw(footer,1,1,"Wipe finished (rc=%d). Attestation: %s (.sig created). Press any key.", rc, attfile.c_str());
                    wrefresh(footer);
                    wgetch(footer);
                    break;
                } else if(c=='q' || c=='Q') { endwin(); return 0; }
            }
        } else if(ch=='q' || ch=='Q') {
            break;
        } else if(ch=='r' || ch=='R') {
            disks = probe_disks(demo_include_loops);
            if(idx >= (int)disks.size()) idx = (int)disks.size()-1;
        }
    }

    endwin();
    return 0;
}
