// Run from the standalone Steam probe. All six endpoints are local to this process.
static bool exchange(Peer &sender, Peer &receiver, Type type, const void *payload, size_t bytes){
    if(!send_packet(sender,type,payload,bytes))return false;
    sockets->FlushMessagesOnConnection(sender.connection);
    auto deadline=GetTickCount64()+1500;
    do {
        SteamNetworkingMessage_t *msg=nullptr;
        int count=sockets->ReceiveMessagesOnConnection(receiver.connection,&msg,1);
        if(count<0)return false;
        if(count==1){
            drnet::Packet packet{};
            bool ok=drnet::decode(msg->m_pData,msg->m_cbSize,packet)&&packet.type==type
                &&packet.size==bytes&&!memcmp(packet.body,payload,bytes)&&receiver.session.accept(packet);
            if(ok&&type==Type::SeatUpdate){drnet::Seat seat{};ok=drnet::read_seat(packet.body,seat);}
            msg->Release();return ok;
        }
        sockets->RunCallbacks();Sleep(1);
    }while(GetTickCount64()<deadline);
    return false;
}
static bool test_local_party(){
    Peer host[3]{},guest[3]{};
    drnet::Seat roster[4]{};
    roster[0].id=self_id;
    bool ok=true;
    for(int i=0;i<3&&ok;i++){
        ok=sockets->CreateSocketPair(&host[i].connection,&guest[i].connection,false,nullptr,nullptr);
        if(!ok)break;
        configure_lanes(host[i].connection);
        configure_lanes(guest[i].connection);
        uint8_t seed[16]{uint8_t(i+1)};
        host[i].session.begin(true,dr_content_fingerprint,seed);
        guest[i].session.begin(false,dr_content_fingerprint,seed);
        roster[i+1].id=76561198000000010ull+i; // Fixture label only.
        auto &pick=roster[i+1].character;snprintf(pick.name,sizeof(pick.name),"Buddy %d",i+2);
        ok=exchange(host[i],guest[i],Type::Challenge,dr_content_fingerprint,32)
            &&exchange(guest[i],host[i],Type::Hello,dr_content_fingerprint,32)
            &&exchange(host[i],guest[i],Type::Ready,dr_content_fingerprint,32)
            &&exchange(guest[i],host[i],Type::Pick,&pick,sizeof(pick));
    }
    for(int i=0;i<3&&ok;i++){
        for(unsigned slot=0;slot<4&&ok;slot++){
            uint8_t body[drnet::SeatBytes];drnet::write_seat(body,slot,roster[slot]);
            ok=exchange(host[i],guest[i],Type::SeatUpdate,body,sizeof(body));
        }
        uint8_t town=1,award[]={1,2},end=0;
        ok=ok&&exchange(host[i],guest[i],Type::Activity,&town,1)
            &&exchange(host[i],guest[i],Type::Award,award,2)
            &&exchange(host[i],guest[i],Type::Activity,&end,1);
    }
    for(int i=0;i<3;i++){
        if(host[i].connection)sockets->CloseConnection(host[i].connection,0,nullptr,false);
        if(guest[i].connection)sockets->CloseConnection(guest[i].connection,0,nullptr,false);
    }
    return ok;
}
struct NetProfileMetrics {
    int loss_pct=0,ping_ms=0;
    bool ok=false,false_kick=false;
    unsigned host_accepted=0,host_dropped=0,guest_frames=0,guest_motions=0,motion_bursts_3plus=0;
    double motion_p50=0,motion_p95=0,motion_p99=0,motion_max=0;
    double scene_p50=0,scene_p95=0,scene_max=0;
    double btn_p50=0,btn_p95=0,btn_max=0;
    int64_t host_max_queue_usec=0;
    int host_max_pend_rel=0,host_max_pend_unrel=0;
};
static double pct_of(std::vector<double> v,double q){
    if(v.empty())return 0.0;
    std::sort(v.begin(),v.end());
    size_t idx=size_t(q*(v.size()-1)+0.5);
    if(idx>=v.size())idx=v.size()-1;
    return v[idx];
}
static NetProfileMetrics run_loss_profile(int loss_pct){
    NetProfileMetrics out{};out.loss_pct=loss_pct;
    Peer host{},guest{};
    if(!sockets->CreateSocketPair(&host.connection,&guest.connection,true,nullptr,nullptr))return out;
    configure_lanes(host.connection);
    configure_lanes(guest.connection);
    uint8_t seed[16]{9,7,5,uint8_t(3+loss_pct)};
    host.session.begin(true,dr_content_fingerprint,seed);
    guest.session.begin(false,dr_content_fingerprint,seed);
    bool ok=exchange(host,guest,Type::Challenge,dr_content_fingerprint,32)
        &&exchange(guest,host,Type::Hello,dr_content_fingerprint,32)
        &&exchange(host,guest,Type::Ready,dr_content_fingerprint,32);
    // Global FakePacket* applies to both endpoints in one process: 20ms send + 20ms recv = 40ms one-way = 80ms RTT.
    // Set loss only on Send so each packet in either direction experiences exact loss_pct% loss (0, 2, 5, 12%).
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,float(loss_pct));
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Recv,0.0f);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send,20);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Recv,20);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Avg,5.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Max,18.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Pct,50.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Recv_Avg,0.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Recv_Max,0.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Recv_Pct,0.0f);
    drmission::Receiver rx{};
    drmission::HostInputLatch host_latch{};
    uint32_t dir_seq=0,frame_num=0;int16_t win_left=0;
    std::vector<double> motion_gaps,scene_gaps,btn_latencies;
    std::vector<uint64_t> pending_btn_press_us;
    uint64_t last_motion_us=0,last_scene_us=0;
    bool false_kick=false;
    for(int tick=0;tick<360&&ok&&!false_kick;tick++){
        uint64_t now=GetTickCount64();
        uint64_t now_us=mission::monotonic_us();
        // Legitimate active guest (~30 pkt/s: every other 16ms tick) + periodic button press/release taps every 12 ticks (~192ms).
        if(tick%2==0){
            bool press=(tick>=30&&tick%12==0);
            drmission::Input in{1,int8_t(tick%4<2?127:-127),0,uint8_t(press?1:0)};
            ok=send_packet(guest,Type::MissionInput,&in,sizeof(in));
            if(ok&&press)pending_btn_press_us.push_back(now_us);
        }
        // Host 20 Hz scene + TileCol scroll + 60 Hz PlayerMotion on non-scene ticks.
        if(tick%3==0){
            ++frame_num;
            bool first=frame_num==1;
            if(!first&&win_left<100)win_left++;
            drmission::Frame f{1,frame_num,win_left,0,1,1,1,0,200,200,
                first?drmission::AllRows:0ull,first?0ull:(uint64_t(1)<<(drmission::Columns-1))};
            ok=ok&&send_packet(host,Type::MissionFrame,&f,sizeof(f));
            if(first){
                for(int y=0;y<drmission::Rows&&ok;y++){
                    drmission::TileRow row{};row.number=frame_num;row.row=uint8_t(y);row.sprite[0][0]=1;
                    ok=send_packet(host,Type::MissionTiles,&row,sizeof(row));
                }
            }else if(ok){
                drmission::TileCol col{};col.number=frame_num;col.col=drmission::Columns-1;col.sprite[0][0]=2;
                ok=send_packet(host,Type::MissionTileCol,&col,sizeof(col));
            }
            drmission::Actors act{};act.number=frame_num;act.count=1;
            act.values[0]={1,1,int16_t(100+tick),100,0,1,1,1,0,0,0,0,0};
            ok=ok&&send_packet(host,Type::MissionActors,&act,sizeof(act));
        }else if(frame_num>0){
            drmission::PlayerMotion pm{1,frame_num,1,2,{},{}};
            pm.positions[1]={int16_t(100+tick),100,0};pm.anim[1]=uint8_t(1|(1<<1));
            ok=ok&&send_unreliable_motion(host,pm);
        }
        sockets->FlushMessagesOnConnection(guest.connection);
        sockets->FlushMessagesOnConnection(host.connection);
        SteamNetConnectionRealTimeStatus_t st{};
        SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
        if(sockets->GetConnectionRealTimeStatus(host.connection,&st,2,lanes)==k_EResultOK){
            int64_t q=std::max<int64_t>(lanes[0].m_usecQueueTime,lanes[1].m_usecQueueTime);
            int pr=lanes[0].m_cbPendingReliable+lanes[1].m_cbPendingReliable;
            int pu=lanes[0].m_cbPendingUnreliable+lanes[1].m_cbPendingUnreliable;
            if(q>out.host_max_queue_usec)out.host_max_queue_usec=q;
            if(pr>out.host_max_pend_rel)out.host_max_pend_rel=pr;
            if(pu>out.host_max_pend_unrel)out.host_max_pend_unrel=pu;
            if(st.m_nPing>0)out.ping_ms=st.m_nPing;
        }
        sockets->RunCallbacks();
        SteamNetworkingMessage_t *msgs[96];
        int hc=sockets->ReceiveMessagesOnConnection(host.connection,msgs,32);
        for(int i=0;i<hc;i++){
            drnet::Packet p{};
            bool v=drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&host.session.accept(p);
            if(!v)ok=false;
            else{
                auto rr=host.rate.check(p.type,now);
                if(rr==drnet::RateResult::Accept){
                    out.host_accepted++;
                    if(p.type==Type::MissionInput){drmission::Input in;memcpy(&in,p.body,sizeof(in));host_latch.receive(in,false,p.seq,dir_seq);}
                }else if(rr==drnet::RateResult::Drop){
                    out.host_dropped++;
                    if(p.type==Type::MissionInput){drmission::Input in;memcpy(&in,p.body,sizeof(in));host_latch.receive(in,true,p.seq,dir_seq);}
                }else false_kick=true;
            }
            msgs[i]->Release();
        }
        if(host_latch.poll_tick_buttons()&1){
            if(!pending_btn_press_us.empty()){
                uint64_t sent_us=pending_btn_press_us.front();pending_btn_press_us.erase(pending_btn_press_us.begin());
                uint64_t apply_us=mission::monotonic_us();
                if(apply_us>=sent_us)btn_latencies.push_back(double(apply_us-sent_us)/1000.0);
            }
        }
        int gc=sockets->ReceiveMessagesOnConnection(guest.connection,msgs,96);
        unsigned tick_motions=0;
        uint64_t rx_us=mission::monotonic_us();
        for(int i=0;i<gc;i++){
            drnet::Packet p{};
            const bool is_unrel=msgs[i]->m_cbSize>=6&&static_cast<const uint8_t*>(msgs[i]->m_pData)[5]==1;
            if(is_unrel){
                bool v=drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&p.unreliable;
                if(v){
                    auto us=guest.session.accept_unreliable(p);
                    drmission::PlayerMotion m;memcpy(&m,p.body,sizeof(m));
                    if(us==drnet::UnreliableStatus::Stale&&drmission::valid_motion_wire(m)){
                        // Benign out-of-order unreliable datagram ignored.
                    }else if(us==drnet::UnreliableStatus::Accepted&&drmission::valid_motion_wire(m)){
                        if(drmission::motion_applicable(m,rx)){
                            out.guest_motions++;tick_motions++;
                            if(last_motion_us&&out.guest_motions>5)motion_gaps.push_back(double(rx_us-last_motion_us)/1000.0);
                            last_motion_us=rx_us;
                        }
                    }else v=false;
                }
                if(!v)ok=false;
                msgs[i]->Release();
                continue;
            }
            bool v=drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&guest.session.accept(p);
            if(v){
                const uint32_t prev_shown=rx.shown.header.number;
                if(p.type==Type::MissionFrame){drmission::Frame f;memcpy(&f,p.body,sizeof(f));v=rx.begin(f,1);}
                else if(p.type==Type::MissionTiles){drmission::TileRow r;memcpy(&r,p.body,sizeof(r));v=rx.tile(r,64);}
                else if(p.type==Type::MissionTileCol){drmission::TileCol c;memcpy(&c,p.body,sizeof(c));v=rx.col(c,64);}
                else if(p.type==Type::MissionActorRemovals){drmission::ActorRemovals rm;memcpy(&rm,p.body,sizeof(rm));v=rx.removals(rm);}
                else if(p.type==Type::MissionActors){drmission::Actors a;memcpy(&a,p.body,sizeof(a));v=rx.actors(a,64);}
                if(v&&rx.shown.header.number!=prev_shown){
                    out.guest_frames++;
                    if(last_scene_us&&out.guest_frames>3)scene_gaps.push_back(double(rx_us-last_scene_us)/1000.0);
                    last_scene_us=rx_us;
                }
            }
            if(!v)ok=false;
            msgs[i]->Release();
        }
        if(tick_motions>=3)out.motion_bursts_3plus++;
        Sleep(16);
    }
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,0.f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Recv,0.f);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send,0);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Recv,0);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Avg,0.f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Max,0.f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Pct,0.f);
    sockets->CloseConnection(host.connection,0,nullptr,false);
    sockets->CloseConnection(guest.connection,0,nullptr,false);
    out.false_kick=false_kick;
    out.motion_p50=pct_of(motion_gaps,0.50);out.motion_p95=pct_of(motion_gaps,0.95);
    out.motion_p99=pct_of(motion_gaps,0.99);out.motion_max=pct_of(motion_gaps,1.0);
    out.scene_p50=pct_of(scene_gaps,0.50);out.scene_p95=pct_of(scene_gaps,0.95);out.scene_max=pct_of(scene_gaps,1.0);
    out.btn_p50=pct_of(btn_latencies,0.50);out.btn_p95=pct_of(btn_latencies,0.95);out.btn_max=pct_of(btn_latencies,1.0);
    out.ok=ok&&!false_kick&&out.host_accepted>=120&&out.guest_frames>=60&&out.guest_motions>=100;
    return out;
}
// Exercise real SteamNetworkingSockets UDP loopback across 0%, 2%, 5%, and 12% loss
// at 80 ms RTT + jitter, recording lag/stall metrics and verifying zero false kicks,
// then verify a runaway flood bot soft-drops and kicks with legal reason 1005.
static bool test_network_conditions_and_flood(){
    if(!sockets||!netutils)return false;
    const int losses[4]={0,2,5,12};
    NetProfileMetrics results[4]{};
    bool ok=true;
    for(int idx=0;idx<4;idx++){
        results[idx]=run_loss_profile(losses[idx]);
        if(!results[idx].ok)ok=false;
    }
    // Phase 2: Verify runaway flood bot drops first, then kicks with legal reason 1005 delivered to guest.
    bool saw_drop=false,kicked_1005=false,guest_saw_1005=false;
    if(ok){
        Peer host{},guest{};
        if(sockets->CreateSocketPair(&host.connection,&guest.connection,true,nullptr,nullptr)){
            configure_lanes(host.connection);
            configure_lanes(guest.connection);
            uint8_t seed[16]{11,13,17,19};
            host.session.begin(true,dr_content_fingerprint,seed);
            guest.session.begin(false,dr_content_fingerprint,seed);
            bool hs=exchange(host,guest,Type::Challenge,dr_content_fingerprint,32)
                &&exchange(guest,host,Type::Hello,dr_content_fingerprint,32)
                &&exchange(host,guest,Type::Ready,dr_content_fingerprint,32);
            if(hs){
                drmission::Input spam{1,127,0,1};
                for(int i=0;i<620;i++)send_packet(guest,Type::MissionInput,&spam,sizeof(spam));
                sockets->FlushMessagesOnConnection(guest.connection);
                for(int poll=0;poll<40&&!kicked_1005;poll++){
                    sockets->RunCallbacks();
                    SteamNetworkingMessage_t *msgs[32];
                    int hc=sockets->ReceiveMessagesOnConnection(host.connection,msgs,32);
                    uint64_t now=GetTickCount64();
                    for(int i=0;i<hc;i++){
                        if(kicked_1005){msgs[i]->Release();continue;}
                        drnet::Packet p{};
                        if(drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&host.session.accept(p)){
                            auto rr=host.rate.check(p.type,now);
                            if(rr==drnet::RateResult::Drop)saw_drop=true;
                            else if(rr==drnet::RateResult::Kick){
                                kicked_1005=true;
                                sockets->CloseConnection(host.connection,1005,"Rate limit exceeded",false);
                                host.connection=0;
                            }
                        }
                        msgs[i]->Release();
                    }
                    Sleep(5);
                }
                for(int poll=0;poll<40&&kicked_1005&&!guest_saw_1005;poll++){
                    sockets->RunCallbacks();
                    SteamNetConnectionInfo_t info{};
                    if(sockets->GetConnectionInfo(guest.connection,&info)&&info.m_eEndReason==1005)guest_saw_1005=true;
                    Sleep(10);
                }
            }
            if(host.connection)sockets->CloseConnection(host.connection,0,nullptr,false);
            if(guest.connection)sockets->CloseConnection(guest.connection,0,nullptr,false);
        }
    }
    char report_file[MAX_PATH];snprintf(report_file,sizeof(report_file),"%s\\steam-net-sim-test.json",save_dir);
    if(FILE *f=fopen(report_file,"w")){
        fprintf(f,"{\n  \"protocol\": %u,\n  \"profiles\": [\n",unsigned(drnet::Version));
        for(int i=0;i<4;i++){
            const auto &r=results[i];
            fprintf(f,"    {\"loss_pct\":%d,\"ping_ms\":%d,\"ok\":%s,\"false_kick\":%s,\"host_accepted\":%u,\"host_dropped\":%u,\"guest_frames\":%u,\"guest_motions\":%u,\"motion_gap_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"p99\":%.2f,\"max\":%.2f},\"motion_bursts_3plus\":%u,\"scene_gap_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"max\":%.2f},\"button_press_to_apply_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"max\":%.2f},\"host_max_queue_usec\":%lld,\"host_max_pending_reliable\":%d,\"host_max_pending_unreliable\":%d}%s\n",
                r.loss_pct,r.ping_ms,r.ok?"true":"false",r.false_kick?"true":"false",
                r.host_accepted,r.host_dropped,r.guest_frames,r.guest_motions,
                r.motion_p50,r.motion_p95,r.motion_p99,r.motion_max,r.motion_bursts_3plus,
                r.scene_p50,r.scene_p95,r.scene_max,r.btn_p50,r.btn_p95,r.btn_max,
                (long long)r.host_max_queue_usec,r.host_max_pend_rel,r.host_max_pend_unrel,i<3?",":"");
        }
        fprintf(f,"  ],\n  \"flood_soft_dropped\":%s,\n  \"flood_kicked_1005\":%s,\n  \"guest_received_reason_1005\":%s\n}\n",
            saw_drop?"true":"false",kicked_1005?"true":"false",guest_saw_1005?"true":"false");
        fclose(f);
    }
    return ok&&saw_drop&&kicked_1005&&guest_saw_1005;
}
